"""Check guarded span execution separately from whole-process timings.

AI-authored by OpenAI GPT-6.3 Astra. Requires Clang, a native executor
build and Python 3. Run with make NATIVE_EXECUTORS=1 bench-wpo-loop-numbers
ARGS="--out NEW_DIR". Uses the held-out sizes of the six-mode experiment.
"""
import argparse
from collections import Counter
import json
import os
from pathlib import Path
import platform
import re
import shlex
import shutil
import statistics
import subprocess
import time

from wpo_array_transfer import build_settings
from wpo_jit_modes import CASES
from wpo_machine_strips import ARITHMETIC_OPS, OPCODES, probe_plan
from wpo_spec_layout import AOT_FLAGS, C_FLAGS, GAME, ROOT, sha256


CLI = ROOT / "build/bender"
WORKLOADS = ("fannkuch", "nbody", "spectralnorm")
ARMS = ("native", "wpo", "loops", "c")


def require(ok, reason):
    if not ok:
        raise RuntimeError(reason)


def evaluate(name, out, env, timings, strips=False):
    out.mkdir()
    source = GAME / f"{name}.ben"
    c_source = GAME / f"ports/c/{name}.c"
    small, large = CASES[name]
    result = {"inputs": [small, large], "sources": {p.name: sha256(p.read_bytes())
              for p in (source, c_source)}, "builds": {}, "probes": {}}

    def run(argv, **flags):
        start = time.perf_counter_ns()
        p = subprocess.run(argv, cwd=out, env={**env, **flags}, capture_output=True,
                           stdin=subprocess.DEVNULL, timeout=240)
        elapsed = (time.perf_counter_ns() - start) / 1e6
        require(not p.returncode, (argv, p.returncode, p.stderr[-2000:]))
        return p, elapsed

    oracle = {}
    for size in (small, large):
        oracle[size] = run([CLI, "--no-jit", source, size], BENDER_NATIVE_EXECUTORS="0")[0].stdout
        (out / f"vm-{size}.out").write_bytes(oracle[size])
    require(oracle[small] == (GAME / "expected" / f"{name}.{small}.out").read_bytes(), name)

    def build(arm, probe=False, boxed=False):
        if arm == "c":
            settings = {}
            argv = [*shlex.split(env.get("CC", "cc")), *C_FLAGS, c_source, "-o", out / arm, "-lm"]
        else:
            settings = build_settings("native" if arm == "native" else "off")
            enabled = arm in ("probe", "boxed-probe", "loops", "full-loops")
            settings.update(BENDER_NATIVE_EXECUTORS="1", BENDER_WPO_SITES=str(int(probe)),
                            BENDER_WPO_NOTES="1", BENDER_WPO_LOCAL_NUMBERS=str(int(enabled)),
                            BENDER_WPO_AOT_LOCAL_NUMBERS=str(int(enabled and not strips)),
                            BENDER_WPO_LOOP_NUMBERS=str(int(enabled)))
            if strips:
                settings["BENDER_WPO_LOCAL_STRIPS"] = str(int(enabled))
            if arm in ("full", "full-loops"):
                settings.update(BENDER_WPO_GLOBAL_ARRAYS="1", BENDER_WPO_UNBOXED_LENGTH_I32="1",
                                BENDER_WPO_I32_FULL_WRITE="1")
            if boxed:
                settings["BENDER_NATIVE_LOOP_STRIP"] = "0"
            argv = [CLI, "--aot", source, *AOT_FLAGS, "-o", out / arm]
            if probe:
                argv.append("--native-telemetry")
        p, _ = run(argv, **settings)
        log = p.stdout + b"\n" + p.stderr
        (out / f"{arm}.log").write_bytes(log)
        entry = {"argv": list(map(str, argv)), "settings": settings,
                 "binary": sha256((out / arm).read_bytes())}
        result["builds"][arm] = entry
        if arm == "c":
            return
        code = (out / f"{arm}-native/native.c").read_bytes()
        require(code.count(b"/* WPO i32 full overwrite */") == int(arm in ("full", "full-loops")),
                (name, arm, "unexpected full-write selection"))
        spans = re.findall(r"^wpo-machine-span (\d+) (.+) pc=(\d+) resume=(\d+)$",
                           log.decode(errors="replace"), re.M)
        require(code.count(b"/* WPO local binary64 storage */") == len(spans), (name, arm))
        for ident, _, pc, _ in spans:
            require(code.count(f"if (nx_{ident}_span_{pc}(s))".encode()) == 1, (name, arm, pc))
        entry.update(native=sha256(code), spans=spans)
        if strips:
            plans = re.findall(r"^wpo-local-strip (\d+) (.+) header=(\d+) pc=(\d+) resume=(\d+) "
                               r"inputs=(guarded|proved) ssa=(.+)$", log.decode(errors="replace"), re.M)
            require(not spans and code.count(b"/* WPO local strip arithmetic */") == len(plans)
                    and code.count(b"/* checked machine strip at ") == len(plans), (name, arm, plans))
            require(enabled or not plans, (name, arm))
            entry["strips"] = plans

    def probe(arm, boxed):
        build(arm, True, boxed)
        sites = {(n, int(pc)): int(end) - int(pc)
                 for _, n, pc, end in result["builds"][arm]["spans"]}
        require(len(sites) == len(result["builds"][arm]["spans"]), "ambiguous site")
        if strips:
            plans = result["builds"][arm]["strips"]
            definitions, _ = probe_plan(
                [("strip_ops", ident, n, int(h), int(pc), int(end))
                 for ident, n, h, pc, end, _kind, _ids in plans],
                (out / f"{arm}.log").read_bytes(), (out / f"{arm}-native/native.c").read_bytes())
            for _, function, _, pc, end, kind, _ in result["builds"][arm]["strips"]:
                for i in range(int(pc), int(end)):
                    require(sites.setdefault((function, i), kind) == kind, "ambiguous strip PC")
        sizes = [(False, small), (True, small)]
        if strips and timings:
            sizes.append((False, large))
        for force, size in sizes:
            label = arm + ("-forced" if force else "-large" if size == large else "")
            path = out / f"{label}.json"
            p, _ = run([out / arm, "--work-profile", path, size], BENDER_WPO_SITES="1",
                       BENDER_NATIVE_FORCE_DEOPT=str(int(force)))
            require(p.stdout == oracle[size], (name, label))
            data = json.loads(Path(str(path) + ".sites.json").read_text())
            require(data["dropped"] == data["truncated"] == 0, "incomplete counters")
            by_name = {}
            seen = set()
            for row in data["sites"]:
                hits, misses = row["span_hits"], row["span_misses"]
                if strips:
                    require(not hits and not misses, "unexpected boxed fallback hook")
                    ops = row["strip_ops"]
                    require(type(ops) is int and ops >= 0, "invalid strip count")
                    if ops:
                        ident, words = definitions[row["name"]]
                        pc = row["pc"]
                        require(row["source"] == str(source) and len(words) == row["words"]
                                and type(pc) is int and 0 <= pc < len(words)
                                and (ident, pc) not in seen and row["word"] == words[pc]
                                and OPCODES[words[pc] & 255] == row["op"] in ARITHMETIC_OPS,
                                (name, "unmatched strip site", row))
                        seen.add((ident, pc))
                        kind = sites[row["name"], row["pc"]]
                        totals = by_name.setdefault(row["name"], Counter())
                        totals.update(arithmetic=ops)
                        totals[kind] += ops
                    continue
                if hits or misses:
                    key = row["name"], row["pc"]
                    require(key in sites and (not force or not hits), (name, key, hits))
                    totals = by_name.setdefault(row["name"], Counter())
                    totals.update(hits=hits, misses=misses, arithmetic=hits * sites[key])
            result["probes"][label] = by_name
            if strips and not force:
                expected = {"nbody": {"advance"}, "spectralnorm": {"Au", "Atu"}, "fannkuch": set()}
                require(expected[name] <= by_name.keys(), (name, label, "missing hot loop"))
            print(name, label, by_name, flush=True)
        return sites

    sites = probe("probe", False)
    if not strips and not any(c["hits"] for c in result["probes"]["probe"].values()):
        probe("boxed-probe", True)
    if timings:
        compiled = (*ARMS, "full", "full-loops") if name == "fannkuch" else ARMS
        for arm in compiled:
            build(arm)
        require(not result["builds"]["wpo"]["spans"], "unexpected baseline span")
        require(result["builds"]["loops"]["spans"] == result["builds"]["probe"]["spans"],
                "probe and timed span plans differ")
        if strips:
            require(result["builds"]["loops"]["strips"] == result["builds"]["probe"]["strips"],
                    "probe and timed strip plans differ")

        commands = {arm: [out / arm, large] for arm in compiled}
        result["unscored"] = {}
        sbcl, chez = shutil.which("sbcl"), shutil.which("chez") or shutil.which("chezscheme")
        if sbcl:
            lisp = GAME / f"sbcl-best/{name}.lisp"
            fasl = out / "game.fasl"
            flags = [sbcl, "--noinform", "--no-userinit", "--no-sysinit", "--non-interactive"]
            run([*flags, "--eval", f"(compile-file {json.dumps(str(lisp))} :output-file {json.dumps(str(fasl))})"])
            commands["sbcl"] = [*flags, "--load", fasl, "--eval", f"(game-main {large})"]
            result["sources"][lisp.name] = sha256(lisp.read_bytes())
        else:
            result["unscored"]["sbcl"] = "SBCL unavailable"
        if chez:
            script = GAME / f"ports/chez/{name}.ss"
            commands["chez"] = [chez, "--script", script, large]
            result["sources"][script.name] = sha256(script.read_bytes())
        else:
            result["unscored"]["chez"] = "Chez Scheme unavailable"
        result["launch"] = {arm: list(map(str, command)) for arm, command in commands.items()}

        def launch(arm):
            p, ms = run(commands[arm])
            require(p.stdout == oracle[large], (name, arm, large, p.stdout, oracle[large]))
            return ms

        arms = tuple(commands)
        result["warm"] = {arm: launch(arm) for arm in arms}
        blocks = []
        # A balanced Latin square for even panels. Each arm occupies
        # every position once and follows every other arm once.
        offsets = [i // 2 if not i % 2 else -(i + 1) // 2 for i in range(len(arms))]
        for block in range(len(arms)):
            order = [arms[(block + offset) % len(arms)] for offset in offsets]
            before = os.getloadavg()[0]
            samples = {arm: launch(arm) for arm in order}
            blocks.append({"ms": samples, "load": [before, os.getloadavg()[0]]})
        medians = {arm: statistics.median(b["ms"][arm] for b in blocks) for arm in arms}
        wins = sum(b["ms"]["loops"] < b["ms"]["wpo"] for b in blocks)
        result.update(blocks=blocks, median_ms=medians, wins=wins)
        print(name, large, medians, "wins", wins, "of", len(blocks), flush=True)
    result["executed"] = bool(sites and any(c["arithmetic"] for c in result["probes"]["probe"].values()))
    (out / "results.json").write_text(json.dumps(result, indent=2) + "\n")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--check-only", action="store_true")
    parser.add_argument("--strips", action="store_true",
                        help="Use SSA inside existing raw ARM64 loops with boxed span hooks off")
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "WPO_", "JANET_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_NUM_THREADS="1",
               BENDER_TIMESLICE="0", BENDER_TOOLS=str(ROOT / "tools"), XDG_CACHE_HOME=str(out / "cache"))
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    version = subprocess.check_output([CLI, "-v"], env=env, text=True).strip()
    require(revision[:9] in version, (revision, version))
    result = {"revision": revision, "version": version, "platform": platform.platform(),
              "cli": sha256(CLI.read_bytes()), "workloads": {}}
    for name in WORKLOADS:
        result["workloads"][name] = evaluate(name, out / name, env, not args.check_only, args.strips)
    (out / "summary.json").write_text(json.dumps(result, indent=2) + "\n")


if __name__ == "__main__":
    main()

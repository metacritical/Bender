"""Check guarded span execution separately from whole-process timings.

AI-authored by OpenAI GPT-6.3 Astra. Requires Clang, a native executor
build and Python 3. Run with make NATIVE_EXECUTORS=1 bench-wpo-loop-numbers
ARGS="--out NEW_DIR". Uses the held-out sizes of the six-mode experiment.
"""
import argparse
from collections import Counter
import itertools
import json
import os
from pathlib import Path
import platform
import re
import shlex
import statistics
import subprocess
import time

from wpo_array_transfer import build_settings
from wpo_jit_modes import CASES
from wpo_spec_layout import AOT_FLAGS, C_FLAGS, GAME, ROOT, sha256


CLI = ROOT / "build/bender"
WORKLOADS = ("fannkuch", "nbody", "spectralnorm")
ARMS = ("wpo", "loops", "c")


def require(ok, reason):
    if not ok:
        raise RuntimeError(reason)


def evaluate(name, out, env, timings):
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
            settings = build_settings("off")
            settings.update(BENDER_NATIVE_EXECUTORS="1", BENDER_WPO_SITES=str(int(probe)),
                            BENDER_WPO_NOTES="1", BENDER_WPO_LOCAL_NUMBERS="1",
                            BENDER_WPO_AOT_LOCAL_NUMBERS="1",
                            BENDER_WPO_LOOP_NUMBERS=str(int(arm != "wpo")))
            if boxed:
                settings["BENDER_NATIVE_LOOP_STRIP"] = "0"
            argv = [CLI, "--aot", source, *AOT_FLAGS, "-o", out / arm]
        p, _ = run(argv, **settings)
        log = p.stdout + b"\n" + p.stderr
        (out / f"{arm}.log").write_bytes(log)
        entry = {"argv": list(map(str, argv)), "settings": settings,
                 "binary": sha256((out / arm).read_bytes())}
        result["builds"][arm] = entry
        if arm == "c":
            return
        code = (out / f"{arm}-native/native.c").read_bytes()
        spans = re.findall(r"^wpo-machine-span (\d+) (.+) pc=(\d+) resume=(\d+)$",
                           log.decode(errors="replace"), re.M)
        require(code.count(b"/* WPO local binary64 storage */") == len(spans), (name, arm))
        for ident, _, pc, _ in spans:
            require(code.count(f"if (nx_{ident}_span_{pc}(s))".encode()) == 1, (name, arm, pc))
        entry.update(native=sha256(code), spans=spans)

    def probe(arm, boxed):
        build(arm, True, boxed)
        sites = {(n, int(pc)): int(end) - int(pc)
                 for _, n, pc, end in result["builds"][arm]["spans"]}
        require(len(sites) == len(result["builds"][arm]["spans"]), "ambiguous site")
        for force in (False, True):
            label = arm + ("-forced" if force else "")
            path = out / f"{label}.json"
            p, _ = run([out / arm, "--work-profile", path, small], BENDER_WPO_SITES="1",
                       BENDER_NATIVE_FORCE_DEOPT=str(int(force)))
            require(p.stdout == oracle[small], (name, label))
            data = json.loads(Path(str(path) + ".sites.json").read_text())
            require(data["dropped"] == data["truncated"] == 0, "incomplete counters")
            by_name = {}
            for row in data["sites"]:
                hits, misses = row["span_hits"], row["span_misses"]
                if hits or misses:
                    key = row["name"], row["pc"]
                    require(key in sites and (not force or not hits), (name, key, hits))
                    totals = by_name.setdefault(row["name"], Counter())
                    totals.update(hits=hits, misses=misses, arithmetic=hits * sites[key])
            result["probes"][label] = by_name
            print(name, label, by_name, flush=True)
        return sites

    sites = probe("probe", False)
    if not result["probes"]["probe"]:
        probe("boxed-probe", True)
    if timings:
        for arm in ARMS:
            build(arm)
        require(not result["builds"]["wpo"]["spans"], "unexpected baseline span")
        require(result["builds"]["loops"]["spans"] == result["builds"]["probe"]["spans"],
                "probe and timed span plans differ")

        def launch(arm):
            p, ms = run([out / arm, large])
            require(p.stdout == oracle[large], (name, arm, large))
            return ms

        result["warm"] = {arm: launch(arm) for arm in ARMS}
        blocks = []
        for order in itertools.permutations(ARMS):
            before = os.getloadavg()[0]
            samples = {arm: launch(arm) for arm in order}
            blocks.append({"ms": samples, "load": [before, os.getloadavg()[0]]})
        medians = {arm: statistics.median(b["ms"][arm] for b in blocks) for arm in ARMS}
        wins = sum(b["ms"]["loops"] < b["ms"]["wpo"] for b in blocks)
        result.update(blocks=blocks, median_ms=medians, wins=wins)
        print(name, large, medians, "wins", wins, "of", len(blocks), flush=True)
    result["executed"] = bool(sites and any(c["hits"] for c in result["probes"]["probe"].values()))
    (out / "results.json").write_text(json.dumps(result, indent=2) + "\n")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--check-only", action="store_true")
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
        result["workloads"][name] = evaluate(name, out / name, env, not args.check_only)
    (out / "summary.json").write_text(json.dumps(result, indent=2) + "\n")


if __name__ == "__main__":
    main()

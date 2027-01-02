"""AI-authored current wave comparison: one token, fresh processes, exact outputs."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import resource
import runpy
from statistics import median
import subprocess
import sys
from tempfile import TemporaryDirectory
from time import perf_counter_ns

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / "bench/micro/panel"))
import ruby_native
from langs import Skip

SCREEN = HERE.parent / "micro/trampoline-wave-screen"
WAVE = runpy.run_path(str(SCREEN / "run.py"))
REFS = runpy.run_path(str(SCREEN / "mode_inputs.py"))
RSS_KIB = 5 * 1024 * 1024
PHASES = ("spawn_ms", "wave_ms", "total_ms")
GAME_SETTINGS = {"LC_ALL": "C", "BENDER_NO_PROFILE": "1", "BENDER_JIT": "off",
                 "BENDER_NUM_THREADS": "1", "RAYON_NUM_THREADS": "1"}


def game_order(names, i):
    """Balance launch position and pair order across ten five-way blocks or actor pairs."""
    offset = (i + 1) % len(names)
    order = list(names[offset:] + names[:offset])
    if len(names) == 5 and i >= 5:
        order.reverse()
    return order


def game_build(exe, src, hops):
    """Require both exact training output and the profile from this isolated build."""
    folder = exe.with_name(exe.name + ".optimization")
    data = json.loads((folder / "build.json").read_text())
    log = (folder / "production.log").read_text()
    unit = "fibers" if src.name == "wave-fiber.ben" else "procs"
    output = f"{unit}={hops} result={hops}\n".encode()
    kernel = re.findall(r"^native-lib (\d+) kernels ", log, re.M)
    budget = re.findall(r"^wpo-scalar-budget requested=(\d+) effective=(\d+) selected=(\d+)", log, re.M)
    if (data["flags"] or not data["profile_accepted"] or data["backend"] != "c"
            or data["source_sha256"] != sha(src) or data["binary_sha256"] != sha(exe)
            or data["training_stdout_sha256"] != hashlib.sha256(output).hexdigest()
            or data["commands"][-1][3:-2] != ["--no-incremental", "--production", "--backend",
                                               "c", "--no-jit", "--shared-pgo"]
            or len(kernel) != 1 or len(budget) != 1):
        raise ValueError(f"unexpected production build; inspect {folder}")
    return {"shared_pgo": True, "native_kernels": int(kernel[0]), "scalar_budget": list(map(int, budget[0])),
            "native_sha256": sha(exe.with_name(exe.name + "-native") / "native.c"),
            "build_receipt_sha256": sha(folder / "build.json"), "production_log_sha256": sha(folder / "production.log")}


def command(argv, env, cwd=ROOT, limit=180):
    return subprocess.run(argv, stdin=subprocess.DEVNULL, capture_output=True, text=True,
                          env=env, cwd=cwd, timeout=limit, check=True)


def sha(path):
    with path.open("rb") as inp:
        return hashlib.file_digest(inp, "sha256").hexdigest()


def medians(blocks):
    result = {}
    for label in blocks[0]["order"]:
        all_rows = [b["rows"][label] for b in blocks]
        valid = [r for r in all_rows if r["ok"]]
        result[label] = {"passes": len(valid), "attempts": len(all_rows)}
        if valid and (len(valid) == len(all_rows) or label not in NATIVE_PEERS):
            result[label].update(
                {k: median(r["phase"][k] for r in valid) for k in PHASES},
                wall_ms=median(r["wall_s"] for r in valid) * 1000,
                peak_rss_mib=median(r["peak_rss_bytes"] for r in valid) / 2**20,
            )
    return result


NATIVE_PEERS = ("natalie-fiber", "clojurenative-trampoline")


def add_native_peers(arms, report, work, env):
    for name, label, source in zip(ruby_native.COMPILER_PEERS, NATIVE_PEERS, ("wave.rb", "wave.jank")):
        try:
            tool = ruby_native.tool_setup(None, name)
        except Skip as exc:
            report["native_peer_skips"][label] = str(exc)
            continue
        version = ruby_native.capture(tool[1], tool[2], work, 30)
        if version["rc"] != 0 or not version["stdout"].strip():
            report["native_peer_skips"][label] = "version probe failed"
            continue
        report["native_peer_versions"][label] = version["stdout"].strip()
        directory = work / label
        directory.mkdir()
        src = HERE / source
        if name == "natalie":
            exe = directory / "app"
            cmd = [*tool[4], exe, src]
            start = perf_counter_ns()
            try:
                command(cmd, {k: v for k, v in env.items() if k not in ("RUBYLIB", "RUBYOPT")}, directory)
            except (subprocess.CalledProcessError, subprocess.TimeoutExpired) as exc:
                report["native_peer_skips"][label] = f"AOT build failed: {exc.stderr}"
                continue
            report["builds"][label] = {
                "offline_build_ms": (perf_counter_ns() - start) / 1e6,
                "artifact_sha256": sha(exe), "command": list(map(str, cmd)),
            }
            argv = [exe]
        else:
            argv = [*tool[0], src, "--"]
        arms[label] = (argv, src, {}, False)


def screen(args):
    runtime = args.runtime.resolve()
    vm = runtime / "build/bender"
    game = getattr(args, "game_wpo", None)
    toolenv = {k: v for k, v in os.environ.items()
               if not k.startswith(("BENDER_", "JANET_", "ERL_", "WAVE_", "WPO_"))}
    toolenv.update(BENDER_NO_PROFILE="1", BENDER_TOOLS=str(runtime / "tools"))
    version = command([vm, "--version"], toolenv).stdout.strip()
    if not version.endswith("-" + args.revision[:9]):
        raise SystemExit(f"Bender version {version!r} does not match {args.revision}")
    if (runtime / "build/.native-executors-mode").read_text().strip() != "enabled":
        raise SystemExit("build the runtime with NATIVE_EXECUTORS=1 (without loop-JIT flags)")
    args.out.mkdir(parents=True, exist_ok=False)
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    inputs = ["wave.ben", "wave-fiber.ben", "wave.go", "wave.erl", "wave.py",
              "wave.rb", "wave-rust/Cargo.toml", "wave-rust/Cargo.lock", "wave-rust/src/main.rs"]
    if getattr(args, "native_peers", False):
        inputs.append("wave.jank")
    report = {
        "schema": 1, "revision": args.revision, "bender": version, "launcher_sha256": sha(vm),
        "hops": args.hops, "rounds": args.rounds, "machine": platform.platform(),
        "hardware": command(["sysctl", "hw.model", "hw.ncpu", "hw.memsize"], toolenv).stdout,
        "method": "local screen, not quiet-host qualification; original serial dependency-chain ports",
        "rss_cap_kib": RSS_KIB, "input_sha256": {p: sha(HERE / p) for p in inputs},
        "builds": {}, "checks": {}, "blocks": [], "audits": {},
        "native_peer_skips": {}, "native_peer_versions": {},
        "python": sys.version.split()[0], "ruby": command(["ruby", "--version"], toolenv).stdout.strip(),
    }

    def save():
        (args.out / "receipt.json").write_text(json.dumps(report, indent=2) + "\n")

    with TemporaryDirectory(prefix="wave-refresh-", dir=args.out) as d:
        work = Path(d)
        optimized = "c" if game else getattr(args, "optimized", None)
        refs, ref_builds = (REFS["build_references"](work, toolenv)
                            if not optimized or game == "fibers" else ({}, {}))
        report["builds"].update(ref_builds)
        fibers, actors = HERE / "wave-fiber.ben", HERE / "wave.ben"
        arms = {
            "bender-fibers-off": ([vm, "--no-jit", fibers], fibers, {}, False),
            "bender-fibers-auto": ([vm, fibers], fibers, {}, False),
            "bender-procs-local": ([vm, "--no-jit", actors], actors, {}, False),
            "bender-procs-routed-11": ([vm, "--no-jit", actors], actors, {"BENDER_LANES": "11"}, False),
            **{label: (cmd, fibers, env, True) for label, (cmd, env) in refs.items()},
            "python-asyncio": ([sys.executable, HERE / "wave.py"], actors, {}, False),
            "ruby-fiber": (["ruby", HERE / "wave.rb"], actors, {}, False),
        }
        if optimized:
            arms = {}
            report["optimized"] = optimized
            if game:
                report.update(game_wpo=game, settings=GAME_SETTINGS, warmups={})
                toolenv.update(CC="/usr/bin/clang", LC_ALL="C", BENDER_NUM_THREADS="1",
                               BENDER_PATH=str(runtime / "lib"))
            for mode, src, extra in (("fibers", fibers, {}), ("procs-local", actors, {}),
                                     ("procs-routed-11", actors, {"BENDER_LANES": "11"})):
                if game and (game == "fibers") != (mode == "fibers"):
                    continue
                label = f"bender-{mode}-game-wpo" if game else f"bender-{mode}-optimized-{optimized}"
                exe = args.out.resolve() / label
                cmd = [sys.executable, HERE.parent/"optimized_build.py", optimized, vm, src, exe, "", str(args.hops)]
                if game:
                    cmd.insert(2, "--production-defaults")
                start = perf_counter_ns()
                command(cmd, {**toolenv, **extra}, runtime, limit=900)
                report["builds"][label] = {
                    "offline_build_ms": (perf_counter_ns()-start)/1e6,
                    "artifact_sha256": sha(exe), "command": list(map(str, cmd))}
                if game:
                    report["builds"][label].update(game_build(exe, src, args.hops))
                arms[label] = ([exe], src, extra, False)
            if game == "fibers":
                arms.update({label: (cmd, fibers, env, True) for label, (cmd, env) in refs.items()})
        elif getattr(args, "native_peers", False):
            add_native_peers(arms, report, work, toolenv)
        legacy = (("bender-fibers-plain-aot", []), ("bender-fibers-native-aot", ["--native"]))
        if game == "fibers":
            legacy = legacy[1:]
        elif optimized:
            legacy = ()
        for label, flags in legacy:
            exe = work / label
            cmd = [vm, "--aot", fibers, "-o", exe, "--no-auto-pgo", "--no-jit", *flags]
            start = perf_counter_ns()
            command(cmd, toolenv, runtime)
            report["builds"][label] = {
                "offline_build_ms": (perf_counter_ns() - start) / 1e6,
                "artifact_sha256": sha(exe), "command": list(map(str, cmd)),
            }
            arms[label] = ([exe], fibers, {}, False)

        def trial(name, i, n, audit=False):
            cmd, src, extra, reference = arms[name]
            extra = {**(GAME_SETTINGS if game else {}), **extra, **({"BENDER_JIT_REPORT": "1"} if audit else {})}
            row = WAVE["trial"](n, "off", i, "bender", src, binaries=work,
                                extra=extra, command=[*cmd, n], reference=reference,
                                retain_proc_timings=True, rss_limit_kib=RSS_KIB)
            print(i, n, name, row["ok"], row.get("phase", row.get("guard")), flush=True)
            return row

        for name in arms:
            report["checks"][name] = trial(name, -1, min(args.hops, 10_000))
        save()
        if not all(row["ok"] for name, row in report["checks"].items() if name not in NATIVE_PEERS):
            raise SystemExit("check-size failure; see receipt.json")
        for name in NATIVE_PEERS:
            if name in report["checks"] and not report["checks"][name]["ok"]:
                report["native_peer_skips"][name] = "check-size result rejected"
        names = tuple(name for name in arms if name not in report["native_peer_skips"])
        if game:
            for name in names:
                report["warmups"][name] = trial(name, -2, args.hops)
                save()
                if not report["warmups"][name]["ok"]:
                    raise SystemExit("full-size warm-up failure; see receipt.json")
        for i in range(args.rounds):
            order = (game_order(names, i) if game else
                     [names[(i + (j if i % 2 == 0 else -j)) % len(names)] for j in range(len(names))])
            block = {"order": order, "rows": {}}
            report["blocks"].append(block)
            for name in order:
                block["rows"][name] = trial(name, i, args.hops)
                save()
        if not optimized:
            audit = trial("bender-fibers-auto", args.rounds, args.hops, audit=True)
            receipt = re.search(r"auto-jit: compiled=(\d+) entries=(\d+)", audit.get("stderr", ""))
            report["audits"]["fiber-auto"] = {"launch": audit,
                                              "jit_units": int(receipt[1]) if receipt else None,
                                              "jit_entries": int(receipt[2]) if receipt else None}
        report["medians"] = medians(report["blocks"])
        assert report["launcher_sha256"] == sha(vm)
        save()
        if game and not all(row["ok"] for b in report["blocks"] for row in b["rows"].values()):
            raise SystemExit("incomplete production comparison; see receipt.json")
    return report


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--runtime", type=Path, default=ROOT)
    p.add_argument("--revision", required=True)
    p.add_argument("--out", type=Path, required=True)
    p.add_argument("--hops", type=int, default=1_000_000)
    p.add_argument("--rounds", type=int)
    p.add_argument("--game-wpo", choices=("fibers", "actors"),
                   help="Game production defaults with shared feedback and ten balanced rounds")
    p.add_argument("--native-peers", action="store_true", help="include Natalie AOT and ClojureNative")
    p.add_argument("--optimized", choices=("c", "direct"), help="only Bender native, production WPO with fresh feedback")
    a = p.parse_args()
    if a.rounds is None:
        a.rounds = 10 if a.game_wpo else 5
    if a.game_wpo and (a.optimized or a.native_peers or a.rounds != 10 or a.hops != 1_000_000):
        p.error("--game-wpo requires ten million-hop rounds without other mode switches")
    if a.optimized and a.native_peers:
        p.error("--optimized is Bender-only")
    if platform.system() != "Darwin" or not (1 <= a.hops <= 1_000_000 and 1 <= a.rounds <= 20):
        p.error("requires macOS, 1–1,000,000 hops and 1–20 rounds")
    print(json.dumps(screen(a)["medians"], indent=2))

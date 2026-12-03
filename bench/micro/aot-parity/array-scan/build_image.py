"""AI-authored opt-in research compiler driver for a user's Bender source file."""

import argparse
import json
import os
import platform
import shlex
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent)]
from compile import compile_native, compile_runtime, explain, once, regions
from panel_build import LINK_FLAGS, sha


def build(source, out, runtime, *, plan_only=False, audit=False):
    if not plan_only and (platform.system(), platform.machine()) != ("Darwin", "arm64"):
        raise SystemExit("this experimental executable backend supports arm64 macOS")
    if not source.is_file():
        raise FileNotFoundError(source)
    out.mkdir(parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_NATIVE_EXECUTORS="1", BENDER_NO_PROFILE="1", BENDER_TOOLS=str(runtime / "tools"),
               BENDER_NATIVE_ARRAY_REGIONS="0")  # independent predecessor experiment
    vm = runtime / "build/bender"
    costs = {}

    def cmd(label, argv):
        t = time.perf_counter()
        with (out / f"{label}.log").open("w") as log:
            p = subprocess.run(argv, cwd=runtime, env=env, stdout=log, stderr=subprocess.STDOUT, check=False)
        if p.returncode:
            raise RuntimeError(f"{label} failed: {out / (label + '.log')}")
        costs[label] = (time.perf_counter() - t) * 1000

    cmd("analysis", [vm, HERE / "sites.ben", runtime / "tools/callgraph.ben", source, out / "sites.tsv"])
    sites = regions(out / "sites.tsv")
    report = explain(sites)
    plan = out / "explain.json"
    plan.write_text(json.dumps(report, indent=2) + "\n")
    print(f"{len(sites)} eligible scan sites; {plan}")
    if plan_only:
        return
    if not sites:
        raise SystemExit("no scan region; see the plan or use ordinary --aot")
    cmd("emit", [vm, "--aot", source, "--native", "--no-auto-pgo", "-c", "-o", out / "app"])
    native = compile_native((out / "app-native/native.c").read_text(), sites, True)
    nsites = len({tuple(s["words"]) for s in sites})
    if audit:
        anchor = "void native_init(BenderTable *env) {"
        native = once(native, anchor, anchor + "\nextern void ascan_report(void); atexit(ascan_report);")
    (out / "native.c").write_text(native)
    amalg = runtime / "build/c/bender.c"
    (out / "runtime.c").write_text(compile_runtime(amalg.read_text(), sites))
    cc = shlex.split(os.environ.get("CC", "cc"))
    flags = ["-std=c99", "-g", "-Ibuild", "-Isrc/include", "-Isrc/conf", "-DBENDER_NATIVE_TELEMETRY=0"]
    cmd(
        "runtime",
        [
            *cc,
            *flags,
            "-O2",
            "-fPIC",
            "-fvisibility=hidden",
            "-DBENDER_NATIVE_EXECUTORS",
            *(["-DASCAN_AUDIT", f"-DASCAN_SITES={nsites}"] if audit else []),
            "-c",
            out / "runtime.c",
            "-o",
            out / "runtime.o",
        ],
    )
    cmd(
        "link",
        [
            *cc,
            *flags,
            *LINK_FLAGS,
            out / "app.c",
            out / "native.c",
            out / "runtime.o",
            "-lm",
            "-ldl",
            "-lpthread",
            "-o",
            out / "app",
        ],
    )
    (out / "build.json").write_text(
        json.dumps(
            {
                "source_sha256": sha(source),
                "plan_sha256": sha(plan),
                "input_amalgamation_sha256": sha(amalg),
                "binary_sha256": sha(out / "app"),
                "audit": audit,
                "offline_ms": costs,
            },
            indent=2,
        )
        + "\n"
    )
    print(out / "app")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("source", type=Path)
    p.add_argument("directory", type=Path, help="new output directory")
    p.add_argument("--runtime", type=Path, default=HERE.parents[3])
    p.add_argument("--explain-only", action="store_true")
    p.add_argument(
        "--audit", action="store_true", help="untimed binary: print observed counts per generated body"
    )
    a = p.parse_args()
    build(
        a.source.resolve(),
        a.directory.resolve(),
        a.runtime.resolve(),
        plan_only=a.explain_only,
        audit=a.audit,
    )

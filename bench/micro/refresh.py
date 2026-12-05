#!/usr/bin/env python3
"""AI-authored same-host timing refresh for the eight vendored Julia workloads."""

import argparse
from datetime import datetime, timezone
import json
import math
import os
from pathlib import Path
import platform
import shutil
from statistics import median
import subprocess
import sys
import time

from refresh_inputs import Inputs, sha

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
SRC = HERE / "upstream"
NAMES = ("recursion_fibonacci", "parse_integers", "userfunc_mandelbrot",
         "recursion_quicksort", "iteration_pi_sum", "matrix_statistics",
         "matrix_multiply", "print_to_file")
# Bender-only rows printed after the upstream eight (AI-authored): kept for
# tracking, never compared with other languages.
EXTRA_NAMES = ("matrix_statistics_loops",)
JULIA = ("julia", "--startup-file=no", "--history-file=no", "--threads=1,0",
         "--gcthreads=1,0", "--math-mode=ieee")
CONTROLS = dict.fromkeys(("OMP_NUM_THREADS", "OPENBLAS_NUM_THREADS", "MKL_NUM_THREADS",
                         "GOMAXPROCS", "JULIA_NUM_THREADS", "NUMBA_NUM_THREADS",
                         "VECLIB_MAXIMUM_THREADS", "BENDER_NO_PROFILE"), "1")
CONTROLS.update(BENDER_LANES="0", LC_ALL="C")
VERSIONS = {
    "c": ["cc", "--version"], "fortran": ["gfortran", "--version"], "go": ["go", "version"],
    "julia": ["julia", "--version"], "javascript": ["node", "--version"], "lua": ["luajit", "-v"],
    "rust": ["rustc", "--version"], "sbcl": ["sbcl", "--version"], "swift": ["swift", "--version"],
    "java": ["java", "-version"], "scala": ["java", "-version"],
}


def capture(argv, env, cwd=ROOT, timeout=90):
    start = time.perf_counter()
    p = subprocess.run(list(map(str, argv)), cwd=cwd, env=env, capture_output=True,
                       text=True, timeout=timeout)
    return {"wall_ms": (time.perf_counter() - start) * 1000, "status": p.returncode,
            "stdout": p.stdout, "stderr": p.stderr}


def read_rows(stdout, tag):
    result = {}
    for line in stdout.splitlines():
        if not line.startswith(tag + ","):
            continue
        _, name, value = line.split(",")
        value = float(value)
        if name in EXTRA_NAMES:
            continue
        if name not in NAMES or name in result or not math.isfinite(value) or value <= 0:
            raise ValueError(f"invalid {tag} row: {line}")
        result[name] = value
    if set(result) != set(NAMES):
        raise ValueError(f"incomplete {tag} output: {stdout[-500:]}")
    return result


def refresh(args):
    out, runtime, blas = (p.resolve() for p in (args.out, args.runtime, args.blas))
    out.mkdir(parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(("BENDER_", "JANET_", "PI_", "JULIA_"))}
    env.update(CONTROLS)
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=runtime, text=True).strip()
    assert not subprocess.check_output(["git", "status", "--porcelain"], cwd=runtime)
    vm, lib = runtime / "build/bender", runtime / "build/libbender.a"
    assert (runtime / "build/.native-executors-mode").read_text().strip() == "enabled"
    report = {
        "authorship": "AI-authored benchmark execution and analysis under user direction",
        "status": "running", "runtime_revision": revision,
        "started_utc": datetime.now(timezone.utc).isoformat(),
        "host": platform.platform(), "hardware": subprocess.check_output(
            ["/usr/sbin/sysctl", "hw.model", "hw.memsize", "machdep.cpu.brand_string"], text=True).splitlines(),
        "environment": CONTROLS, "runtime_sha256": {"bender": sha(vm), "libbender.a": sha(lib)},
        "homebrew_openblas": {"library": blas.name, "sha256": sha(blas / "lib/libopenblas.dylib")},
        "source_sha256": {str(p.relative_to(SRC)): sha(p) for p in sorted(SRC.rglob("*"))
                          if p.is_file() and p.suffix in (".ben", ".jl", ".go", ".c", ".f90", ".rs",
                                                         ".py", ".lisp", ".js", ".lua", ".java",
                                                         ".scala", ".swift", ".toml", ".xml", ".sbt")},
        "skipped": {}, "preflight": {}, "blocks": [],
    }
    inputs = Inputs(SRC, out, runtime, env, blas)
    report["build_commands"] = inputs.builds
    report["port_adaptations"] = inputs.adaptations

    def save():
        (out / "receipt.json").write_text(json.dumps(report, indent=2) + "\n")

    for name, tool in (("csharp", "dotnet"), ("octave", "octave-cli"), ("r", "Rscript"),
                       ("matlab", "matlab"), ("mathematica", "MathKernel")):
        report["skipped"][name] = f"{tool} not available on host"
    arms = {
        "bender-source": ([vm, SRC / "bender/perf.ben"], {}),
        "bender-aot": inputs.bender(False), "bender-native": inputs.bender(True),
        "julia": ([*JULIA, SRC / "julia/perf.jl"], {}),
        "javascript": (["node", SRC / "javascript/perf.js"], {}),
        "sbcl": (["sbcl", "--noinform", "--no-sysinit", "--no-userinit", "--non-interactive",
                  "--load", SRC / "sbcl/perf.lisp"], {}),
    }
    report["julia_blas"] = capture([*JULIA, "-e",
                                  "using LinearAlgebra; println(BLAS.get_config()); println(BLAS.get_num_threads())"],
                                 env)["stdout"].strip()
    assert report["julia_blas"].splitlines()[-1] == "1"
    for name in ("c", "fortran", "go", "rust", "swift", "python", "java", "scala", "lua"):
        try:
            print("preparing", name, file=sys.stderr, flush=True)
            built = getattr(inputs, name)()
            if name == "python":
                arms.update({a: ([built, SRC / a / "perf.py"], {}) for a in ("python", "numba")})
            else:
                arms[name] = built
        except (AssertionError, OSError, RuntimeError, subprocess.SubprocessError, StopIteration) as e:
            report["skipped"][name] = f"build failed: {e or type(e).__name__}"
            if name == "python":
                arms["python"] = ([sys.executable, SRC / "python/perf.py"], {})
                report["skipped"]["numba"] = report["skipped"].pop("python")
            print("skipped", name, report["skipped"].get(name, "using system Python"), file=sys.stderr)
        save()
    report["commands"] = {k: {"argv": list(map(str, cmd)), "extra_env": extra}
                          for k, (cmd, extra) in arms.items()}
    # Audit the matching emitted code, not the scored image's telemetry mode.
    witness = inputs.bender(True, telemetry=True)
    assert sha(out / "bender-native-native/native.c") == sha(out / "bender-native-audit-native/native.c")
    report["native_work_audit"] = {"argv": list(map(str, witness[0])),
                                   "binary_sha256": sha(witness[0][0]),
                                   "native_sha256": sha(out / "bender-native-audit-native/native.c")}
    report["artifacts_sha256"] = {k: sha(cmd[0]) for k, (cmd, _) in arms.items()
                                 if isinstance(cmd[0], Path)}
    report["versions"] = {}
    for name, (cmd, _) in arms.items():
        ver = VERSIONS.get(name)
        if name in ("python", "numba"):
            ver = [cmd[0], "-c", "import sys,numpy; print(sys.version); print(numpy.__version__)"
                   + ("; import numba; print(numba.__version__)" if name == "numba" else "")]
        if ver:
            version = capture(ver, env)
            report["versions"][name] = version["stdout"].strip() or version["stderr"].strip()

    def run(name, extra=None, trailing=()):
        cmd, settings = witness if name == "bender-native-audit" else arms[name]
        return capture([*cmd, *trailing], {**env, **settings, **(extra or {})})

    expected = b"".join(f"{i} {i+1}\n".encode("ascii") for i in range(1, 100001))
    oracle = None
    for name in (*arms, "bender-native-audit"):
        check = out / f"{name}.print-check"
        native = name == "bender-native-audit"
        bender = name.startswith("bender-")
        profile = out / "native-work.json"
        row = run(name, {"BENDER_MICRO_CHECK_FILE": str(check)} if bender else None,
                  ("--work-profile", profile) if native else ())
        report["preflight"][name] = row
        try:
            if row["status"]:
                raise ValueError(row["stderr"][-1800:].strip() or f"exit {row['status']}")
            tag = "bender" if bender else name
            row["ms"] = read_rows(row["stdout"], tag)
            if bender:
                checks = dict(line.split(",")[1:] for line in row["stdout"].splitlines()
                              if line.startswith("check,") and line.split(",")[1] not in EXTRA_NAMES)
                assert set(checks) == set(NAMES) and check.read_bytes() == expected
                if oracle is None:
                    assert checks["recursion_fibonacci"] == "6765" and checks["userfunc_mandelbrot"] == "14791"
                    oracle = checks
                assert checks == oracle
                report["bender_checks"] = {"values": oracle, "print_sha256": sha(check), "print_bytes": len(expected)}
            if native:
                report["native_work"] = json.loads(profile.read_text())["deterministic"]
                assert report["native_work"]["native_entries"] > 0
        except (ValueError, AssertionError) as exc:
            if bender or name == "julia":
                save()
                raise
            report["skipped"][name] = f"preflight failed: {exc}"
            del arms[name]
        print("preflight", name, "skipped" if name not in arms else "passed", file=sys.stderr, flush=True)
        save()

    audit = run("bender-native", {"BENDER_JIT_REPORT": "1"})
    assert audit["status"] == 0 and "auto-jit:" in audit["stderr"]
    report["native_jit_audit"] = audit["stderr"].splitlines()
    for open_or_close in ("before", "after"):
        report[open_or_close] = {}
    names = tuple(arms)
    offsets = tuple(i // 2 + 1 if i % 2 else -(i // 2) for i in range(len(names)))
    host = ["/usr/sbin/sysctl", "-n", "vm.swapusage"]
    for block in range(args.blocks):
        order = [names[(block + i) % len(names)] for i in offsets]
        if block % 2:
            order.reverse()
        start = {"load": os.getloadavg(), "swap": capture(host, env)["stdout"].strip()}
        if block == 0:
            report["before"] = start
        rows = {}
        for name in order:
            row = run(name)
            if row["status"]:
                raise RuntimeError(f"{name} scored run failed: {row['stderr']}")
            row["ms"] = read_rows(row["stdout"], "bender" if name.startswith("bender-") else name)
            rows[name] = row
        report["blocks"].append({"order": order, "host": start, "rows": rows})
        save()
        print("timed block", block + 1, "passed", file=sys.stderr, flush=True)
    report["after"] = {"load": os.getloadavg(), "swap": capture(host, env)["stdout"].strip()}
    report["medians_ms"] = {name: {k: median(b["rows"][name]["ms"][k] for b in report["blocks"])
                                   for k in NAMES} for name in names}
    report["median_process_wall_ms"] = {
        name: median(b["rows"][name]["wall_ms"] for b in report["blocks"]) for name in names}
    report["status"] = "complete"
    save()
    print(json.dumps(report["medians_ms"], indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime", type=Path, required=True, help="clean executor-enabled runtime checkout")
    parser.add_argument("--out", type=Path, required=True, help="new private result directory")
    parser.add_argument("--blas", type=Path, default=Path("/opt/homebrew/opt/openblas"))
    parser.add_argument("--blocks", type=int, default=5)
    args = parser.parse_args()
    if args.blocks < 1:
        parser.error("--blocks must be positive")
    refresh(args)

#!/usr/bin/env python3
"""AI-authored execution-mode comparison for the unchanged million-fiber wave."""

import argparse
import json
import os
from pathlib import Path
import platform
import re
import resource
import runpy
import shutil
from statistics import median
import subprocess
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
RUN = runpy.run_path(str(HERE / "run.py"))
INPUTS = runpy.run_path(str(HERE / "mode_inputs.py"))
N = 1_000_000
WORKLOAD = ROOT / "bench/cross-runtime/wave-fiber.ben"
AUDIT = re.compile(r"auto-jit: compiled=(\d+) entries=(\d+) .* backend=(\w+) compile-ns=(\d+)")


def progress(*args):
    print(*args, file=sys.stderr, flush=True)


def compare(out, runtime, tinycc, blocks, n=N, references=False, fresh=None):
    boot = runtime / "build"
    vm, archive = boot / "bender", boot / "libbender.a"
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "ERL_"))}
    env.update(BENDER_TOOLS=str(runtime / "tools"), BENDER_NO_PROFILE="1", XDG_CACHE_HOME=str(out / "cache"))
    sha = RUN["sha256"]
    report = {
        "schema": 1, "status": "running", "hops": n, "requested_blocks": blocks,
        "authorship": "AI-authored unchanged-source execution-mode diagnostic",
        "revision": subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=runtime, text=True).strip(),
        "runtime_status": subprocess.check_output(["git", "status", "--porcelain"], cwd=runtime, text=True),
        "machine": subprocess.check_output(["/usr/sbin/sysctl", "hw.model", "hw.ncpu", "hw.memsize"], text=True),
        "compiler": subprocess.check_output(["cc", "--version"], text=True),
        "input_sha256": {"workload": sha(WORKLOAD), "compiler": sha(vm), "runtime_archive": sha(archive),
                         "tinycc_archive": sha(tinycc)},
        "fresh_runtime": fresh, "builds": {}, "audits": {}, "blocks": [],
    }
    assert not report["runtime_status"], "use a clean runtime tree"
    assert (boot / ".native-executors-mode").read_text().strip() == "enabled", "enable native executors"
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))

    def save():
        (out / "receipt.json").write_text(json.dumps(report, indent=2) + "\n")

    arms = {
        "source-off": ([vm, "--no-jit", WORKLOAD], None),
        "source-auto": ([vm, WORKLOAD], "arm64"),
    }
    builds = [
        ("plain-off", False, "--no-jit", None),
        ("plain-auto", False, None, "arm64"),
        ("native-off", True, "--no-jit", None),
        ("native-auto", True, None, "arm64"),
        ("native-tinycc", True, "--jit=tinycc", "tinycc"),
        ("native-clang", True, "--jit=clang", "clang"),
        ("native-witness", True, "--no-jit", None),
    ]
    for name, native, policy, backend in builds:
        exe = out / name
        cmd = [vm, "--aot", WORKLOAD, "-o", exe, "--no-auto-pgo"]
        if native:
            cmd += ["--native"]
        if name == "native-witness":
            cmd += ["--native-telemetry"]
        if policy:
            cmd += [policy]
        if backend == "tinycc":
            cmd += ["--jit-tcc-lib", tinycc]
        start = time.perf_counter()
        p = subprocess.run(cmd, env=env, cwd=runtime, text=True, capture_output=True, timeout=180)
        build_ms = (time.perf_counter() - start) * 1000
        (out / (name + ".build.log")).write_text(p.stdout + p.stderr)
        p.check_returncode()
        extras = {}
        if native:
            native_dir = exe.with_name(exe.name + "-native")
            extras.update(native_sha256=sha(native_dir / "native.c"))
            for sidecar in ("native-names.txt", "native-executors.txt", "native-array-scans.jdn"):
                f = native_dir / sidecar
                extras[sidecar] = f.read_text().splitlines() if f.exists() else []
        report["builds"][name] = {"command": list(map(str, cmd)), "offline_build_ms": build_ms,
                                  "binary_sha256": sha(exe), **extras}
        arms[name] = ([exe], backend)
        progress("built", name, f"{build_ms:.0f} ms")
        save()
    assert len({b["native_sha256"] for b in report["builds"].values() if "native_sha256" in b}) == 1
    refs, report["reference_builds"] = INPUTS["build_references"](out, env) if references else ({}, {})
    scored_bender = tuple(a for a in arms if a != "native-witness")
    names = (*scored_bender, *refs)

    def trial(arm, block, hops=n, *, audit=False, extra_args=()):
        if arm in refs:
            prefix, extra = refs[arm]
            backend = None
        else:
            prefix, backend = arms[arm]
            extra = {"BENDER_JIT_REPORT": "1"} if audit else None
        row = RUN["trial"](hops, "off", block, "bender", binaries=out,
                           command=[*prefix, *extra_args, hops], extra=extra, reference=arm in refs)
        if not row["ok"]:
            report.update(status="failed", failure={"arm": arm, **row})
            save()
            raise SystemExit(f"trial failed: {arm}; see {out / 'receipt.json'}")
        if audit:
            jit = [AUDIT.fullmatch(line) for line in row["stderr"].splitlines()
                   if line.startswith("auto-jit:")]
            if len(jit) != int(backend is not None) or (jit and (not jit[0] or jit[0][3] != backend)):
                report.update(status="failed", failure={"arm": arm, **row})
                save()
                raise SystemExit(f"JIT audit did not match configured backend: {arm}")
            if jit:
                row["jit_activity"] = {"units": int(jit[0][1]), "entries": int(jit[0][2]), "backend": jit[0][3]}
            else:
                row["jit_activity"] = {"units": 0, "entries": 0, "backend": None}
        progress("audit" if audit else block, arm, hops, row["phase"])
        return row

    report["smoke"] = {}
    for arm in names:
        report["smoke"][arm] = trial(arm, 0, min(n, 100_000))
    report["before"] = RUN["host"]()
    count = len(names)
    offsets = tuple(i // 2 + 1 if i % 2 else -(i // 2) for i in range(count))
    for i in range(blocks):
        # Each full cycle puts every arm in every position exactly once.
        order = [names[(i + j) % count] for j in offsets]
        if (i // count) % 2:
            order.reverse()
        rows = {}
        report["blocks"].append({"order": order, "rows": rows})
        for arm in order:
            rows[arm] = trial(arm, i)
        save()
    for arm in scored_bender:
        report["audits"][arm] = trial(arm, 0, audit=True)
        save()
    # Separate image explicitly enables telemetry; don't time it.
    native_profile = out / "native-work.raw"
    report["native_witness"] = trial("native-witness", 0, extra_args=("--work-profile", native_profile))
    report["native_work"] = json.loads(native_profile.read_text())
    native_profile.unlink()
    for a, b in report["builds"].items():
        assert sha(out / a) == b["binary_sha256"]
    assert sha(vm) == report["input_sha256"]["compiler"] and sha(archive) == report["input_sha256"]["runtime_archive"]
    metrics = ("spawn_ms", "wave_ms", "total_ms", "wall_s", "peak_rss_bytes")
    report["medians"] = {
        a: {k: median((b["rows"][a]["phase"] if k.endswith("_ms") else b["rows"][a])[k]
                              for b in report["blocks"]) for k in metrics} for a in names
    }
    report["comparison_notes"] = {
        "bender": "unchanged ev/go and capacity-one ev/chan; lanes and PGO off",
        "go": "goroutines and unbuffered rendezvous; GOMAXPROCS=1",
        "erlang": "processes and asynchronous mailboxes; one normal scheduler",
        "rust-tokio": "current-thread Tokio; one task and capacity-one mpsc channel per hop; tasks first poll during wave",
    }
    report.update(after=RUN["host"](), status="complete")
    save()
    return report


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--runtime", type=Path, help="use this clean executor-enabled checkout instead of building fresh")
    p.add_argument("--out", type=Path, help="new result directory (default: unique directory in build/)")
    p.add_argument("--tinycc", type=Path, help="pinned static libtcc archive (otherwise build it)")
    p.add_argument("--blocks", type=int, help="default: one position-balanced cycle")
    p.add_argument("--size", type=int, default=N)
    p.add_argument("--jobs", type=int, default=6)
    p.add_argument("--references", action="store_true", help="include Go, Erlang, and Rust/Tokio")
    p.add_argument("--table", action="store_true", help="also print a human-readable summary to stderr")
    a = p.parse_args()
    if not (1 <= a.size <= N and 1 <= a.jobs <= 32 and (a.blocks is None or 1 <= a.blocks <= 22)):
        p.error("size, jobs or block count out of range")
    if a.out is None:
        (ROOT / "build").mkdir(exist_ok=True)
        out = Path(tempfile.mkdtemp(prefix="wave-matrix-", dir=ROOT / "build"))
    else:
        out = a.out.resolve()
        out.mkdir(parents=True, exist_ok=False)
    error = None
    try:
        if (platform.system(), platform.machine()) != ("Darwin", "arm64"):
            raise SystemExit("requires arm64 macOS")
        if a.references:
            missing = [t for t in ("go", "erl", "erlc", "cargo", "rustc") if not shutil.which(t)]
            if missing:
                raise SystemExit("missing reference toolchains: " + ", ".join(missing))
        tinycc = a.tinycc.resolve(strict=True) if a.tinycc else out / "tinycc/src/libtcc.a"
        if not a.tinycc:
            with (out / "tinycc-build.log").open("wb") as log:
                subprocess.run(["sh", ROOT / "tools/build-jit-tinycc.sh", out / "tinycc"], cwd=ROOT,
                               check=True, stdout=log, stderr=subprocess.STDOUT, timeout=300)
        runtime, fresh = (a.runtime.resolve(), None) if a.runtime else INPUTS["fresh_runtime"](out, a.jobs)
        report = compare(out, runtime, tinycc, a.blocks or (11 if a.references else 8), a.size, a.references, fresh)
    except (AssertionError, ValueError, OSError, SystemExit, subprocess.SubprocessError) as exc:
        receipt = out / "receipt.json"
        report = json.loads(receipt.read_text()) if receipt.exists() else {"schema": 1, "hops": a.size}
        error = str(exc) or type(exc).__name__
        report.update(status="failed", error=error)
    report["receipt"] = str(out / "receipt.json")
    text = json.dumps(report, indent=2) + "\n"
    (out / "receipt.json").write_text(text)
    print(text, end="")
    if a.table and not error:
        progress(f"{'mode':<20} {'spawn ms':>9} {'wave ms':>9} {'total ms':>9} {'wall s':>8} {'RSS MiB':>8}")
        for arm, timing in report["medians"].items():
            progress(f"{arm:<20} {timing['spawn_ms']:9.1f} {timing['wave_ms']:9.1f}"
                     f" {timing['total_ms']:9.1f} {timing['wall_s']:8.3f}"
                     f" {timing['peak_rss_bytes'] / 2**20:8.1f}")
    if error:
        raise SystemExit(error)

"""AI-authored, unscored comparison of linked Stage 1 application loops."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import re
import shutil
import statistics
import subprocess

from micro.panel.chez import executable as chez


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "bench/aot-loops"
BENDER = ROOT / "build/bender"
KERNELS = ("reduction", "midpoint", "swap")
ARMS = ("native", "wpo", "machine", "trained", "c", "sbcl", "chez")


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def parse(output, expected=None, timed=False):
    checksums, times = {}, {}
    for line in output.decode("ascii").splitlines():
        kernel, bits, elapsed = line.split(",")
        if kernel in checksums or not re.fullmatch("[0-9a-fA-F]{16}", bits):
            raise ValueError(line)
        checksums[kernel] = bits.lower()
        times[kernel] = float(elapsed)
        if timed and not (math.isfinite(times[kernel]) and times[kernel] > 0):
            raise ValueError(line)
    if set(checksums) != set(KERNELS) or (expected is not None and checksums != expected):
        raise ValueError((checksums, expected))
    return times if timed else checksums


def orders():
    # Odd-size Williams design: all cyclic shifts plus their reverses.
    for direction in (1, -1):
        for offset in range(7):
            yield [ARMS[(offset + i) % 7] for i in (0, 1, 6, 2, 5, 3, 4)[::direction]]


def measure(out, calls, verify_only):
    out.mkdir(parents=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith("BENDER_")}
    env.update(BENDER_JIT="off", BENDER_TIMESLICE="0", BENDER_NUM_THREADS="1",
               BENDER_TOOLS=str(ROOT / "tools"), BENDER_AUTO_PGO_MIN_CALLS="1")

    def run(argv, **options):
        p = subprocess.run(argv, cwd=out, stdin=subprocess.DEVNULL, capture_output=True,
                           timeout=300, env={**env, **options})
        if p.returncode:
            raise RuntimeError((argv, p.stdout, p.stderr))
        return p

    report = dict(revision=run(["git", "-C", ROOT, "rev-parse", "HEAD"]).stdout.decode().strip(),
                  platform=platform.platform(), cpus=os.cpu_count(), compiler=digest(BENDER),
                  n=20000, calls=calls, warmup=64, train_n=500, train_calls=64,
                  builds={}, probes={}, blocks=[])
    args = [str(report["n"]), str(calls)]
    train = ["500", "64"]
    ben = SOURCE / "loops.ben"
    vm = [BENDER, "--no-jit", ben]
    quiet = dict(BENDER_NO_PROFILE="1")
    oracle = parse(run(vm + args, **quiet).stdout)
    report["checksum"] = oracle
    commands = {}

    def build(arm, probe, cold=False):
        machine = arm in ("machine", "trained")
        flags = ["--no-wpo"] if arm == "native" else ["--production"]
        if arm != "trained":
            flags.append("--no-pgo")
        prefix = "probe-" if probe else ""
        exe = out / (prefix + arm)
        settings = dict(BENDER_WPO_AOT_MACHINE=str(int(machine)),
                        BENDER_WPO_SITES=str(int(probe)),
                        XDG_CACHE_HOME=str(out / (prefix + arm + "-cache")))
        p = run([BENDER, "build", ben, "--no-jit", "--no-incremental", *flags, "-o", exe],
                **settings)
        log = p.stdout + p.stderr
        label = "cold" if cold else arm
        (out / (prefix + label + ".log")).write_bytes(log)
        rows = re.findall(rb"^wpo-machine-frame \d+ (\S+) .* weighted=(\d+)$", log, re.M)
        weights = {k.decode(): int(v) for k, v in rows}
        if set(weights) != (set(KERNELS) if machine else set()):
            raise RuntimeError((label, weights))
        if any((v > 0) != (label == "trained") for v in weights.values()):
            raise RuntimeError((label, weights))
        code = out / (prefix + arm + "-native/native.c")
        report["builds"][prefix + label] = dict(binary=digest(exe), generated=digest(code),
                                                 weighted_sites=weights, bytes=exe.stat().st_size)
        if cold:
            expected = run(vm + train, **quiet).stdout
            actual = run([exe, *train], BENDER_WPO_TRAIN_VM="1", **settings).stdout
            if actual != expected:
                raise RuntimeError("training parity")
            return
        if not probe:
            if weights != report["builds"]["probe-" + arm]["weighted_sites"]:
                raise RuntimeError("profile plan differs between probe and timed build")
            if b"bender_native_work_event(" in code.read_bytes():
                raise RuntimeError("site instrumentation in timed build")
            commands[arm] = [exe, *args, "time"]
            parse(run([exe, *args], **quiet).stdout, oracle)
            parse(run([exe, *args], BENDER_NATIVE_FORCE_DEOPT="1",
                      BENDER_NATIVE_NO_CONTINUATION="1", **quiet).stdout, oracle)
            return
        path = out / (arm + ".json")
        parse(run([exe, "--work-profile", path, *args], BENDER_WPO_SITES="1", **quiet).stdout, oracle)
        sites = json.loads(Path(str(path) + ".sites.json").read_text())
        if sites["dropped"] or sites["truncated"]:
            raise RuntimeError("incomplete site probe")
        counts = {}
        for kernel in KERNELS:
            rows = [r for r in sites["sites"] if r["name"] == kernel and r["pc"] == 0]
            hits, misses = [sum(r[k] for r in rows) for k in ("machine_hits", "machine_misses")]
            if misses or hits != (calls + 64 if machine else 0):
                raise RuntimeError((arm, kernel, hits, misses))
            counts[kernel] = hits
        report["probes"][arm] = counts
        parse(run([exe, *args], BENDER_NATIVE_FORCE_DEOPT="1",
                  BENDER_NATIVE_NO_CONTINUATION="1", **quiet).stdout, oracle)

    for probe in (True, False):
        for arm in ARMS[:4]:
            if arm == "trained":
                build(arm, probe, cold=True)
            build(arm, probe)
    cc = shutil.which("clang")
    run([cc, "-std=c11", "-O3", "-fno-fast-math", "-ffp-contract=off", SOURCE / "loops.c", "-o", out / "c"])
    sbcl = ["sbcl", "--noinform", "--no-userinit", "--no-sysinit"]
    fasl = out / "loops.fasl"
    run([*sbcl, "--non-interactive", "--eval",
         f'(compile-file {json.dumps(str(SOURCE / "loops.lisp"))} :output-file {json.dumps(str(fasl))})'])
    compile_ss = out / "compile.ss"
    compile_ss.write_text("(import (chezscheme))\n(parameterize ([optimize-level 3])"
                          " (apply compile-file (cdr (command-line))))\n")
    run([chez(), "--script", compile_ss, SOURCE / "loops.ss", out / "loops.so"])
    commands.update(c=[out / "c", *args],
                    sbcl=[*sbcl, "--script", fasl, *args],
                    chez=[chez(), "--script", out / "loops.so", *args])
    for arm in ARMS[4:]:
        parse(run(commands[arm], **quiet).stdout, oracle)
    if verify_only:
        print("Verified all checksums, profile uses and machine hits:", report["probes"])
        return
    for order in orders():
        block = {"order": order, "ms": {}, "load_before": os.getloadavg()}
        for arm in order:
            block["ms"][arm] = parse(run(commands[arm], **quiet).stdout, oracle, timed=True)
        block["load_after"] = os.getloadavg()
        report["blocks"].append(block)
        (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")
    report["median_ms"] = {k: {a: statistics.median(b["ms"][a][k] for b in report["blocks"])
                               for a in ARMS} for k in KERNELS}
    print(json.dumps(report["median_ms"], indent=2))
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--verify-only", action="store_true")
    opt = parser.parse_args()
    measure(opt.out.resolve(), 64 if opt.verify_only else 512, opt.verify_only)

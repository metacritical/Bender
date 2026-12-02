"""AI-authored independent fib(20) timing harness. Only 'measure' starts a panel."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import shlex
import shutil
import statistics
import subprocess
import sys
import time

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))  # use our sibling module even with python -I
from scratch import ROOT, SUITE, admit_fib_lds, bender_fib

ARMS = ("vm", "native", "julia")
SETTINGS = {"BENDER_NATIVE_EXECUTORS": "1", "BENDER_NO_PROFILE": "1"}


def env():
    return {**{k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "JULIA_"))},
            **SETTINGS}


def invoke(cmd):
    return subprocess.check_output(cmd, cwd=ROOT, env=env(), text=True, timeout=120)


def write_json(path, payload):
    path.write_text(json.dumps(payload, indent=2) + "\n")


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def counter_free(amalg):
    # BENDER_NATIVE_TELEMETRY=0 already removes dispatch/work GC telemetry.
    # These unconditional diagnostic ticks are still on this particular path.
    # Do not touch quantum, trampoline budget, GC pressure or validation state.
    for expr, count in {
        "bender_vm.native_vm_exits++;": 1,
        "bender_vm.native_exit_opcodes[*pc & 0xFF]++;": 1,
        "bender_vm.native_continuations++;": 1,
        "bender_vm.native_continuation_refusals++;": 2,
        "bender_vm.native_returns++;": 1,
        "bender_vm.native_interp_calls++;": 1,
        "bender_native_reason_tick(BENDER_NATIVE_REASON_BUDGET);": 1,
    }.items():
        assert amalg.count(expr) == count, expr
        amalg = amalg.replace(expr, "((void)0);")
    return amalg


def commands(out, julia):
    base = [str(out / "time-fib"), str(out / "fib.ben")]
    jl = [julia, "--startup-file=no", "--history-file=no", "-t1"]
    return {
        "vm": base + ["vm", "20"],
        "native": base + ["native", "20"],
        "julia": jl + [str(out / "fib.jl"), "20"],
    }, jl


def prepare(out):
    julia = shutil.which("julia")
    if julia is None:
        raise RuntimeError("Julia is required")
    out.mkdir(mode=0o700, parents=True, exist_ok=False)
    (out / "fib.ben").write_text(bender_fib())
    fib_jl, = (line for line in (SUITE / "julia/perf.jl").read_text().splitlines() if line.startswith("fib(n) = "))
    (out / "fib.jl").write_text(fib_jl + "\n" + (HERE / "time-fib.jl").read_text())
    header, body = fib_jl.split(" = ", 1)
    (out / "julia-witness.jl").write_text(
        f"const calls = Ref(0)\n{header} = (calls[] += 1; {body})\n"
        "result = fib(parse(Int, only(ARGS)))\n"
        "@assert calls[] == 21891 && result == 6765\n"
        'println("witness,calls=", calls[], ",result=", result)\n'
    )

    original = (ROOT / "build/c/bender.c").read_text()
    amalg = out / "runtime.c"
    amalg.write_text(counter_free(admit_fib_lds(original, witness=True)))
    cc = shlex.split(os.environ.get("CC", "cc"))
    ar = shlex.split(os.environ.get("AR", "ar"))
    common = [*cc, "-std=c99", "-O2", "-fPIC", "-fvisibility=hidden",
              "-DBENDER_NATIVE_EXECUTORS", "-DBENDER_NATIVE_TELEMETRY=0",
              "-Isrc/include", "-Isrc/core", "-Isrc/conf"]
    runtime, archive, executor = (out / name for name in ("runtime.o", "libfib-runtime.a", "fib-executor.o"))
    build = [
        [*common, "-c", amalg, "-o", runtime],
        [*ar, "rcs", archive, runtime],
        [*common, "-Wall", "-Wextra", "-Werror", "-DBENDER_FIB_NO_PROBE",
         "-c", HERE / "fib-executor.c", "-o", executor],
    ]
    for name, flag in (("time-fib", []), ("bender-witness", ["-DBENDER_FIB_WITNESS"])):
        build.append([*common, "-Wall", "-Wextra", "-Werror", *flag, HERE / "time-fib.c",
                      executor, archive, "-lm", "-ldl", "-lpthread", "-o", out / name])
    with (out / "build.log").open("w") as log:
        for cmd in build:
            subprocess.run(cmd, cwd=ROOT, env=env(), stdout=log, stderr=subprocess.STDOUT,
                           check=True, timeout=120)

    arms, jl = commands(out, julia)
    witnesses = {
        "bender": [out / "bender-witness", out / "fib.ben", "native", "20", "once"],
        "julia": [*jl, out / "julia-witness.jl", "20"],
    }
    evidence = {name: invoke(cmd).splitlines() for name, cmd in witnesses.items()}
    assert evidence["bender"] == [
        "result,6765", "witness,quantum=200,push=10944/10945,park=58/51,vm-call=1/0",
    ], evidence["bender"]
    assert evidence["julia"] == ["witness,calls=21891,result=6765"], evidence["julia"]
    # Untimed result gate for the actual timing executable and untouched Julia function.
    for cmd in arms.values():
        assert invoke([*cmd, "once"]).splitlines() == ["result,6765"]
    artifacts = ["fib.ben", "fib.jl", "runtime.c", "libfib-runtime.a", "fib-executor.o",
                 "time-fib", "bender-witness", "julia-witness.jl"]
    receipt = dict(
        authorship="AI-authored independent fib timing harness",
        revision=invoke(["git", "rev-parse", "HEAD"]).strip(),
        host=platform.platform(), cc=invoke([*cc, "--version"]).strip(),
        julia_path=julia, julia_version=invoke([julia, "--version"]).strip(),
        settings=SETTINGS, n=20, frames_per_invocation=21891, bender_quantum=200,
        commands=arms, build=[[str(arg) for arg in cmd] for cmd in build],
        witnesses={name: dict(command=[str(arg) for arg in witnesses[name]], stdout=lines)
                   for name, lines in evidence.items()},
        hashes={name: sha(out / name) for name in artifacts},
    )
    write_json(out / "prepared.json", receipt)
    print("Prepared both timing arms and Julia; untimed witnesses passed. No timings collected.")


def measure(out, blocks, warmups, samples):
    assert blocks > 0 and blocks % len(ARMS) == 0 and warmups > 0 and samples > 0
    dest = out / "timings.json"
    if dest.exists():
        raise FileExistsError(dest)
    config = json.loads((out / "prepared.json").read_text())
    for name, digest in config["hashes"].items():
        assert sha(out / name) == digest, name
    arms, _ = commands(out, config["julia_path"])
    assert arms == config["commands"] and config["settings"] == SETTINGS
    assert invoke([config["julia_path"], "--version"]).strip() == config["julia_version"]
    receipt = dict(prepared=config, blocks=blocks, warmups=warmups, samples=samples, startup=[], warm=[])

    for phase in ("startup", "warm"):
        for block in range(blocks):
            order = ARMS[block % len(ARMS):] + ARMS[:block % len(ARMS)]
            row = dict(order=order, arms={})
            for arm in order:
                first_load = os.getloadavg()[0]
                if phase == "startup":
                    # Prepare argv/env before the start; this interval is spawn through exit.
                    cmd, launch_env = [*arms[arm], "once"], env()
                    start = time.perf_counter_ns()
                    text = subprocess.check_output(cmd, cwd=ROOT, env=launch_env, text=True, timeout=120)
                    elapsed = time.perf_counter_ns() - start
                    assert text.splitlines() == ["result,6765"], (arm, text)
                    result = dict(process_ns=elapsed)
                else:
                    text = invoke([*arms[arm], "warm", str(warmups), str(samples)])
                    lines = [line.split(",") for line in text.splitlines()]
                    assert len(lines) == samples
                    times = [int(ns) for tag, ns, value in lines if tag == "sample" and value == "6765"]
                    assert len(times) == samples and min(times) > 0, (arm, lines)
                    result = dict(sample_ns=times, batch_median_ns=statistics.median(times))
                result.update(load_before=first_load, load_after=os.getloadavg()[0])
                row["arms"][arm] = result
            receipt[phase].append(row)
            write_json(out / "timings.partial.json", receipt)

    receipt["summary"] = {
        arm: {
            "startup_median_ms": statistics.median(b["arms"][arm]["process_ns"] for b in receipt["startup"]) / 1e6,
            "warm_median_us": statistics.median(b["arms"][arm]["batch_median_ns"] for b in receipt["warm"]) / 1e3,
        }
        for arm in ARMS
    }
    write_json(out / "timings.partial.json", receipt)
    (out / "timings.partial.json").rename(dest)
    for arm, result in receipt["summary"].items():
        print(f"{arm}: startup {result['startup_median_ms']:.3f} ms; warm {result['warm_median_us']:.3f} µs")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("phase", choices=("prepare", "measure"))
    parser.add_argument("directory", type=Path)
    parser.add_argument("--blocks", type=int, default=9, help="positive multiple of 3")
    parser.add_argument("--warmups", type=int, default=12)
    parser.add_argument("--samples", type=int, default=40, help="warm samples per process")
    args = parser.parse_args()
    out = args.directory.resolve()
    if args.phase == "prepare":
        prepare(out)
    else:
        measure(out, args.blocks, args.warmups, args.samples)

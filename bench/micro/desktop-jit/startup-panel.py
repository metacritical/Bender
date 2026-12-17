"""AI-authored fresh-process comparison of Bender JIT, AOT, and Julia."""
import argparse
from hashlib import file_digest
import json
import os
from pathlib import Path
import platform
import re
import selectors
import shutil
import statistics
import subprocess
import tempfile
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
UPSTREAM = HERE.parent / "upstream"
VM = ROOT / "build/bender"
EXPECTED = {"pisum": 1.6448340718480652, "mandel": 14791}
ARMS = ("Bender VM", "Bender loop JIT", "Bender native AOT", "Julia")
JULIA_MANDEL = """
function mandel(cr, ci)
    zr, zi = cr, ci
    n = 0
    while n < 80
        zr*zr + zi*zi > 4.0 && break
        t = zr*zr - zi*zi + cr
        zi = (2.0*zr)*zi + ci
        zr = t
        n += 1
    end
    return n
end

function mandelperf()
    total = 0
    for i in 0:20
        ci = (i - 10) / 10.0
        for j in 0:25
            cr = (j - 20) / 10.0
            total += mandel(cr, ci)
        end
    end
    return total
end
"""
BENDER_DRIVER = """
(print "loaded") (flush)
(repeat (scan-number (os/getenv "STARTUP_CALLS" "7"))
  (def start (os/clock :monotonic))
  (def value (KERNEL))
  (def ms (* 1000 (- (os/clock :monotonic) start)))
  (printf "call %.9f %.17g" ms value) (flush))
(os/exit 0)
"""
JULIA_DRIVER = """
println("loaded"); flush(stdout)
for _ in 1:parse(Int, get(ENV, "STARTUP_CALLS", "7"))
    start = time_ns()
    # Dynamic dispatch keeps kernel compilation inside the timed first call.
    value = Base.invokelatest(KERNEL)
    ms = (time_ns() - start) / 1.0e6
    println("call ", ms, " ", value); flush(stdout)
end
"""


def between(text, start, end):
    begin = text.index(start)
    return text[begin:text.index(end, begin)]


def sources(out, workload):
    bender = (UPSTREAM / "bender/perf.ben").read_text()
    julia = (UPSTREAM / "julia/perf.jl").read_text()
    if workload == "pisum":
        bodies = (between(bender, "(def pisum-vol", "# -----"),
                  between(julia, "const _pisum_vol", "@test abs(pisum()"))
        name = "pisum"
    else:
        bodies = (between(bender, "(defn mandel ", "# -----"), JULIA_MANDEL)
        name = "mandelperf"
    files = (out / f"{workload}.ben", out / f"{workload}.jl")
    for path, prefix, body, driver in zip(files, ('(print "ready") (flush)\n',
                                                  'println("ready"); flush(stdout)\n'),
                                         bodies, (BENDER_DRIVER, JULIA_DRIVER), strict=True):
        path.write_text(prefix + body + driver.replace("KERNEL", name))
    return files


def launch(cmd, env, expected, calls, timeout=45):
    lines = []
    with tempfile.TemporaryFile() as stderr:
        start = time.perf_counter_ns()
        deadline = start + timeout * 1_000_000_000
        proc = subprocess.Popen(cmd, env=env, stdout=subprocess.PIPE, stderr=stderr,
                                stdin=subprocess.DEVNULL)
        try:
            with selectors.DefaultSelector() as sel:
                sel.register(proc.stdout, selectors.EVENT_READ)
                pending = b""
                while True:
                    remain = max(0, (deadline - time.perf_counter_ns()) / 1e9)
                    if not sel.select(remain):
                        raise subprocess.TimeoutExpired(cmd, timeout)
                    part = os.read(proc.stdout.fileno(), 4096)
                    observed = (time.perf_counter_ns() - start) / 1e6
                    if not part:
                        break
                    payload = (pending + part).split(b"\n")
                    pending = payload.pop()
                    lines.extend((line.decode(), observed) for line in payload)
            rc = proc.wait(timeout=max(0, (deadline - time.perf_counter_ns()) / 1e9))
            wall = (time.perf_counter_ns() - start) / 1e6
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
            proc.stdout.close()
        stderr.seek(0)
        errors = stderr.read().decode(errors="replace")
    if rc or pending or len(lines) != calls + 2 or [s for s, _ in lines[:2]] != ["ready", "loaded"]:
        raise ValueError(f"bad launch ({rc}) {cmd}: {lines} {errors}")
    samples = []
    for line, _ in lines[2:]:
        tag, ms, value = line.split()
        if tag != "call" or float(value) != expected or not 0 < float(ms) < timeout * 1000:
            raise ValueError(f"bad call: {line}")
        samples.append(float(ms))
    return dict(ready_ms=lines[0][1], loaded_ms=lines[1][1], first_result_ms=lines[2][1],
                calls_ms=samples, wall_ms=wall, stderr=errors)


def digest(path):
    with path.open("rb") as f:
        return file_digest(f, "sha256").hexdigest()


def run(out, blocks):
    julia = shutil.which("julia")
    if not julia:
        raise RuntimeError("Julia is required")
    out.mkdir(parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_NATIVE_EXECUTORS="1",
               BENDER_NO_PROFILE="1", BENDER_LANES="0", BENDER_NUM_THREADS="1",
               JULIA_NUM_THREADS="1", OPENBLAS_NUM_THREADS="1", STARTUP_CALLS="7")
    evidence = dict(revision=subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT,
                                                     text=True).strip(),
                    host=platform.platform(), bender_sha256=digest(VM), workloads={})
    for workload, expected in EXPECTED.items():
        bender, jl = sources(out, workload)
        aot = out / f"{workload}-aot"
        cmd = [VM, "--aot", bender, "--native", "--no-auto-pgo", "--no-jit", "-o", aot]
        start = time.perf_counter_ns()
        with (out / f"{workload}-aot.log").open("wb") as log:
            subprocess.run(cmd, env=env, stdin=subprocess.DEVNULL, stdout=log,
                           stderr=subprocess.STDOUT, check=True, timeout=180)
        build_ms = (time.perf_counter_ns() - start) / 1e6
        commands = dict(zip(ARMS, ([VM, "--no-jit", bender], [VM, bender], [aot],
                                   [julia, "--startup-file=no", "-t1", jl]), strict=True))
        audit = launch(commands["Bender loop JIT"],
                       dict(env, STARTUP_CALLS="1", BENDER_JIT_LOOPS="1", BENDER_JIT_REPORT="1"),
                       expected, 1)
        region = {"pisum": "counted", "mandel": "scalar"}[workload]
        entry = re.search(rf"^direct-{region}: entries=(\d+) iterations=(\d+)$", audit["stderr"], re.M)
        if not entry or not all(int(v) > 0 for v in entry.groups()):
            raise ValueError("no native loop on first call; use a DIRECT_JIT_LOOPS=1 macOS ARM64 build")
        samples = []
        for block in range(blocks):
            order = [ARMS[(block + i) % len(ARMS)] for i in (0, 1, 3, 2)]
            row = {"load_before": os.getloadavg()}
            for arm in order:
                controls = dict(env, BENDER_JIT_LOOPS=str(int(arm == "Bender loop JIT")))
                row[arm] = launch(commands[arm], controls, expected, 7)
            samples.append(row)
        evidence["workloads"][workload] = dict(aot_build_ms=build_ms, first_call_audit=audit, blocks=samples,
                                               source_sha256={p.name: digest(p) for p in (bender, jl)},
                                               aot_sha256=digest(aot),
                                               argv={arm: list(map(str, argv)) for arm, argv in commands.items()})
        print(workload, "validated", flush=True)
    (out / "receipts.json").write_text(json.dumps(evidence, indent=2) + "\n")
    print(report(evidence))


def report(evidence):
    lines = ["| Workload | Mode | Launch to ready (ms) | First call (ms) | Launch to first result (ms) | Warm call (ms) |",
             "|---|---|---:|---:|---:|---:|"]
    for name, record in evidence["workloads"].items():
        for arm in ARMS:
            rows = [b[arm] for b in record["blocks"]]
            values = (statistics.median(r["ready_ms"] for r in rows),
                      statistics.median(r["calls_ms"][0] for r in rows),
                      statistics.median(r["first_result_ms"] for r in rows),
                      statistics.median(statistics.median(r["calls_ms"][1:]) for r in rows))
            lines.append(f"| {name} | {arm} | " + " | ".join(f"{ms:.3f}" for ms in values) + " |")
    return "\n".join(lines)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    parser.add_argument("--blocks", type=int, default=8)
    args = parser.parse_args()
    if args.blocks < 1:
        parser.error("--blocks must be positive")
    run(args.out.resolve(), args.blocks)

#!/usr/bin/env python3
"""AI-authored fiber wave screen and separate unscored proc wave witness."""

import argparse
import datetime
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import re
import resource
import signal
import statistics
import subprocess
import tempfile
import threading
import time


HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
BUILD = HERE / ".build"
WORKLOAD = REPO / "bench" / "cross-runtime" / "wave-fiber.ben"
PROC_WORKLOAD = WORKLOAD.with_name("wave.ben")
PHASE = re.compile(r"(fibers|procs)=(\d+) result=(\d+) spawn_ms=(\d+) wave_ms=(\d+) total_ms=(\d+)")
FIELDS = (
    "root_driver_calls", "specialized_entries", "resumes", "event_waits",
    "normal_completions", "quantum_requeues", "uncontested_requeues", "restarts",
)
RSS_LIMIT_KIB = 3 * 1024 * 1024
MIN_FREE_PERCENT = 25
WALL_LIMIT_S = 120
T_975 = (None, 12.706, 4.303, 3.182, 2.776, 2.571, 2.447, 2.365)


def run_shell(argv):
    return subprocess.check_output(argv, text=True).strip()


def host():
    pressure = run_shell(["/usr/bin/memory_pressure", "-Q"])
    free = int(re.search(r"free percentage: (\d+)%", pressure)[1])
    return {
        "utc": datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds"),
        "load": list(os.getloadavg()),
        "memory_pressure": pressure,
        "free_percent": free,
        "swap": run_shell(["/usr/sbin/sysctl", "-n", "vm.swapusage"]),
    }


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def trial(n, mode, block, kind, workload=WORKLOAD, *, binaries=BUILD, extra=None, command=None,
          reference=False, retain_proc_timings=False, rss_limit_kib=RSS_LIMIT_KIB):
    cmd = [str(p) for p in command] if command is not None else [str(binaries / kind), str(workload), str(n)]
    proc_witness = workload == PROC_WORKLOAD
    unit = "procs" if proc_witness or reference else "fibers"
    controls = {"BENDER_NO_PROFILE": "1", "BENDER_LANES": "0",
                 "BENDER_HASHSEED": f"wave-screen-{block:02d}",
                 "BENDER_ROOT_TURN_REUSE": str(int(mode == "on"))}
    controls.update(extra or {})
    clear_prefixes = ("BENDER_", "JANET_", "PI_", "ERL_", "WAVE_")
    env = {k: v for k, v in os.environ.items() if not k.startswith(clear_prefixes)}
    env.update(controls)
    before = host()
    if before["free_percent"] < MIN_FREE_PERCENT:
        return {"block": block, "kind": kind, "mode": mode, "n": n, "ok": False,
                "before": before, "guard": f"pre-launch free < {MIN_FREE_PERCENT}%"}

    with tempfile.TemporaryFile(dir=binaries) as stdout, tempfile.TemporaryFile(dir=binaries) as stderr:
        started = time.perf_counter()
        proc = subprocess.Popen(cmd, cwd=REPO, env=env, stdin=subprocess.DEVNULL, stdout=stdout, stderr=stderr,
                                start_new_session=True)
        peak = 0
        guard = None
        finished = threading.Event()

        def watchdog():
            nonlocal peak, guard
            while not finished.wait(timeout=0.1):
                sample = subprocess.run(["/bin/ps", "-o", "rss=", "-p", str(proc.pid)],
                                        capture_output=True, text=True).stdout.strip()
                if sample.isdecimal():
                    peak = max(peak, int(sample))
                if peak > rss_limit_kib:
                    guard = f"sampled RSS > {rss_limit_kib} KiB"
                elif time.perf_counter() - started > WALL_LIMIT_S:
                    guard = f"wall > {WALL_LIMIT_S} s"
                if guard:
                    # Kill only the launched process group, never another suite.
                    try:
                        os.killpg(proc.pid, signal.SIGKILL)
                    except ProcessLookupError:
                        pass
                    return

        monitor = threading.Thread(target=watchdog)
        monitor.start()
        _, status, usage = os.wait4(proc.pid, 0)
        wall = time.perf_counter() - started
        finished.set()
        monitor.join()
        proc.returncode = os.waitstatus_to_exitcode(status)
        stdout.seek(0)
        stderr.seek(0)
        out, err = (f.read().decode(errors="replace") for f in (stdout, stderr))

    timings = counts = None
    lines = err.splitlines()
    if command is not None and lines and re.fullmatch(r"native_init: available \d+ frame executors", lines[0]):
        lines = lines[1:]
    phase_line = out.strip("\n") if reference else (lines[0] if lines else "")
    if (match := PHASE.fullmatch(phase_line)):
        units, result, spawn, wave, total = map(int, match.groups()[1:])
        if match[1] == unit and units == result == n:
            timings = {"spawn_ms": spawn, "wave_ms": wave, "total_ms": total}
    if controls.get("BENDER_JIT_REPORT") == "1":
        lines = [line for line in lines if not line.startswith("auto-jit:")]
    if command is not None and "--work-profile" in cmd:
        lines = [line for line in lines if not re.fullmatch(
            r"work-profile: interpreted=\d+ native-ops=\d+ vm-exits=\d+ chained=\d+ \(.*\)",
            line)]
    if kind == "witness" and len(lines) == 2 and lines[1].startswith("wave-count "):
        values = [int(num) for num in lines[1].split()[1:]]
        if len(values) == len(FIELDS):
            counts = dict(zip(FIELDS, values))
    expected_lines = 1 if kind == "bender" else 2
    output_ok = not lines and out == phase_line + "\n" if reference else (
        out == f"{unit}={n} result={n}\n" and len(lines) == expected_lines)
    ok = (proc.returncode == 0 and guard is None and usage.ru_maxrss <= rss_limit_kib * 1024
          and output_ok and timings is not None and (kind != "witness" or counts is not None))
    row = {
        "block": block, "kind": kind, "mode": mode, "n": n, "argv": cmd,
        "env_overrides": controls, "before": before, "exit": proc.returncode,
        "guard": guard, "ok": ok, "stdout": out,
        # Darwin wait4 reports ru_maxrss in bytes; ps rss is in KiB.
        "peak_rss_bytes": usage.ru_maxrss, "peak_sampled_rss_kib": peak, "counts": counts,
    }
    if proc_witness and not retain_proc_timings:
        # Verify the unchanged script's result line but do not retain either clock.
        row["phase_result_verified"] = timings is not None
        row["stderr_without_phase_line"] = "".join(
            line for line in err.splitlines(keepends=True) if not PHASE.fullmatch(line.rstrip("\n")))
    else:
        row.update(stderr=err, phase=timings, wall_s=wall,
                   user_s=usage.ru_utime, sys_s=usage.ru_stime)
    return row


def summarize(pairs):
    metrics = ("spawn_ms", "wave_ms", "total_ms", "wall_s", "peak_rss_bytes")
    stats = {}
    for metric in metrics:
        def value(row):
            return row["phase"][metric] if metric.endswith("_ms") else row[metric]

        before = [value(pair["off"]) for pair in pairs]
        after = [value(pair["on"]) for pair in pairs]
        summary = {"off_median": statistics.median(before), "on_median": statistics.median(after),
                   "on_wins": sum(a < b for b, a in zip(before, after))}
        if all(x > 0 for x in before + after):
            log_ratios = [math.log(a / b) for b, a in zip(before, after)]
            center = statistics.mean(log_ratios)
            summary["paired_geomean_on_over_off"] = math.exp(center)
            if len(pairs) > 1:
                radius = T_975[len(pairs) - 1] * statistics.stdev(log_ratios) / math.sqrt(len(pairs))
                summary["exploratory_95pct_paired_interval"] = [math.exp(center - radius),
                                                                math.exp(center + radius)]
        stats[metric] = summary
    return stats


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    task = parser.add_mutually_exclusive_group()
    task.add_argument("--smoke", action="store_true", help="check both builds at 100,000 fibers")
    task.add_argument("--proc-witness", action="store_true", help="run one unscored proc trial per setting")
    parser.add_argument("--pairs", type=int, choices=range(1, 9), help="timed fiber pairs (default: 8)")
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    if platform.system() != "Darwin":
        parser.error("this runner uses Darwin wait4 and memory_pressure")
    if args.proc_witness and args.pairs is not None:
        parser.error("--proc-witness does not run timing pairs")
    default_out = "proc-witness.json" if args.proc_witness else ("smoke.json" if args.smoke else "results.json")
    out = args.out or (HERE / default_out)
    if out.resolve().parent != HERE:
        parser.error("keep experiment evidence under this directory")
    build = json.loads((HERE / "build.json").read_text())
    for binary in (("witness",) if args.proc_witness else ("bender", "witness")):
        if sha256(BUILD / binary) != build["sha256"][binary]:
            raise SystemExit(f"{binary} SHA-256 does not match build.json")
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    n = 100_000 if args.smoke else 1_000_000
    workload = PROC_WORKLOAD if args.proc_witness else WORKLOAD
    rows = []
    report = {
        "authorship": "AI-authored screen",
        "workload": str(workload.relative_to(REPO)),
        "workload_sha256": sha256(workload),
        "host": platform.platform(),
        "hardware": run_shell(["/usr/sbin/sysctl", "hw.model", "hw.memsize", "hw.ncpu"]),
        "before": host(), "rss_limit_kib": RSS_LIMIT_KIB, "wall_limit_s": WALL_LIMIT_S,
        "minimum_free_percent": MIN_FREE_PERCENT, "n": n, "build": build, "trials": rows,
    }
    if args.proc_witness:
        report["scored"] = False

    def save():
        out.write_text(json.dumps(report, indent=2) + "\n")

    def one(mode, block, kind):
        row = trial(n, mode, block, kind, workload)
        rows.append(row)
        save()
        print(kind, block, mode, row.get("phase"), row.get("peak_rss_bytes"), row.get("counts"),
              "OK" if row["ok"] else f"FAILED (see {out})", flush=True)
        if not row["ok"]:
            raise SystemExit(1)
        return row

    pairs = []
    if not args.proc_witness:
        for block in range(1 if args.smoke else (args.pairs or 8)):
            order = ("off", "on") if block % 2 == 0 else ("on", "off")
            pairs.append({mode: one(mode, block, "bender") for mode in order})
    count_pair = {mode: one(mode, 0, "witness")["counts"] for mode in ("off", "on")}
    common = ("root_driver_calls", "resumes", "event_waits", "normal_completions",
              "quantum_requeues", "uncontested_requeues")
    report["witness_counts"] = count_pair
    report["witness_shared_counts_match"] = all(count_pair["off"][field] == count_pair["on"][field]
                                               for field in common)
    if pairs:
        report["paired_stats"] = summarize(pairs)
    report["after"] = host()
    save()
    if not count_pair["on"]["specialized_entries"] or count_pair["off"]["specialized_entries"]:
        raise SystemExit("witness did not verify selected scheduler paths")
    if count_pair["off"]["restarts"]:
        raise SystemExit("unexpected restarts with optimization off")


if __name__ == "__main__":
    main()

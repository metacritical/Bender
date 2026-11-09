#!/usr/bin/env python3
"""Cross-runtime trampoline-wave comparison at Bender dd1d66e8.

Arms (each builds a chain of N units; unit i receives v, forwards v+1; the
sink's value MUST equal N -- see bench/cross-runtime/README.md):

  bender-procs-l0    wave.ben, BENDER_LANES=0 (single VM)
  bender-procs-l11   wave.ben, BENDER_LANES=11
  bender-fibers      wave-fiber.ben (ev/go + ev/chan, VM-local)
  go                 wave-go (goroutines + unbuffered channels)
  erlang             wave.erl (spawn + receive), +P 8000000
  python-asyncio     wave.py (asyncio Tasks + Queue(maxsize=1))
  python-gen         wave-gen.py (plain generator trampoline; NOT actors)
  ruby-fiber         wave.rb (Fibers + one-slot mailbox, lazy start)
  ruby-fiber-eager   wave.rb with WAVE_RB_EAGER=1 (parked stacks; small N)
  ruby-ractor        wave-ractor.rb (Ractors)
  ruby-thread        wave-thread.rb (Threads + SizedQueue(1); small N)

Method:
  * strictly sequential, one fresh process per trial, REPS reps per size;
  * the arm order rotates between reps;
  * before every trial: load1 from `uptime` and a pgrep for foreign
    benchmark/test processes. If load1 > 6 or a foreign process is present,
    wait up to 5 min (polling); if still noisy, run anyway and flag the
    sample (`noisy`), which excludes it from medians;
  * `/usr/bin/time -l` wraps the runtime: external wall, max RSS, peak
    memory footprint;
  * a trial passes only if exit 0, not timed out, and result == N;
  * TIMEOUT_S wall cap: on breach the runtime (child of time) is SIGKILLed;
  * memory guard: if kern.memorystatus_level falls below MEM_GUARD_LEVEL the
    runtime is killed and the trial recorded as `memory-guard`;
  * after a timeout or memory-guard, the arm's remaining reps at that size are
    recorded as `skipped` (not re-run); larger sizes are still attempted;
  * failures, timeouts and skips are written to trials.jsonl, never dropped;
  * --rerun-noisy re-runs every noisy sample (appending, tagged `rerun_of`).

Env: every BENDER*/JANET* variable is removed; Bender arms set
BENDER_NO_PROFILE=1 (+ BENDER_LANES where stated).
"""

from __future__ import annotations

import argparse
import datetime as dt
import json
import os
import pathlib
import re
import signal
import subprocess
import sys
import time

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parent.parent.parent
CR = REPO / "bench" / "cross-runtime"
BENDER = REPO / "build" / "bender"
LOGS = HERE / "logs"
TRIALS = HERE / "trials.jsonl"

REPS = 3
TIMEOUT_S = 600.0
LOAD_MAX = 6.0
LOAD_WAIT_S = 300.0
POLL_S = 15.0
MEM_GUARD_LEVEL = 8
FOREIGN = r"runsuites\.sh|/tmp/wt-[^ ]*/build/bender|make .*-j"

MAIN = [10_000, 100_000, 500_000, 1_000_000]


def arms() -> list[dict]:
    b = {"BENDER_NO_PROFILE": "1"}
    return [
        {"tag": "bender-procs-l0", "argv": [str(BENDER), str(CR / "wave.ben")],
         "env": {**b, "BENDER_LANES": "0"}, "sizes": MAIN},
        {"tag": "bender-procs-l11", "argv": [str(BENDER), str(CR / "wave.ben")],
         "env": {**b, "BENDER_LANES": "11"}, "sizes": MAIN},
        {"tag": "bender-fibers", "argv": [str(BENDER), str(CR / "wave-fiber.ben")],
         "env": b, "sizes": MAIN},
        {"tag": "go", "argv": [str(CR / "wave-go")], "sizes": MAIN},
        {"tag": "erlang", "argv": ["erl", "-noshell", "+P", "8000000", "-pa", str(CR),
                                   "-eval"], "erlang": True, "sizes": MAIN},
        {"tag": "python-asyncio", "argv": ["python3", str(CR / "wave.py")], "sizes": MAIN},
        {"tag": "python-gen", "argv": ["python3", str(CR / "wave-gen.py")], "sizes": MAIN},
        {"tag": "ruby-fiber", "argv": ["ruby", str(CR / "wave.rb")], "sizes": MAIN},
        {"tag": "ruby-fiber-eager", "argv": ["ruby", str(CR / "wave.rb")],
         "env": {"WAVE_RB_EAGER": "1"}, "sizes": [10_000, 100_000]},
        {"tag": "ruby-ractor", "argv": ["ruby", str(CR / "wave-ractor.rb")], "sizes": MAIN},
        {"tag": "ruby-thread", "argv": ["ruby", str(CR / "wave-thread.rb")],
         "sizes": [1_000, 4_000, 10_000]},
    ]


RE_RESULT = re.compile(r"\bresult=(\d+)")
RE_PHASE = re.compile(r"spawn_ms=([\d.]+)\s+wave_ms=([\d.]+)\s+total_ms=([\d.]+)")
RE_REAL = re.compile(r"^\s*([\d.]+) real", re.M)
RE_RSS = re.compile(r"^\s*(\d+)\s+maximum resident set size", re.M)
RE_FOOT = re.compile(r"^\s*(\d+)\s+peak memory footprint", re.M)


def sh(cmd: list[str]) -> str:
    try:
        return subprocess.run(cmd, capture_output=True, text=True, timeout=20).stdout
    except (OSError, subprocess.TimeoutExpired):
        return ""


def load1() -> float | None:
    m = re.search(r"load averages?:\s*([\d.]+)", sh(["uptime"]))
    return float(m[1]) if m else None


def foreign() -> list[str]:
    out = sh(["pgrep", "-fl", FOREIGN])
    me = str(os.getpid())
    return [l[:160] for l in out.splitlines() if l and not l.startswith(me + " ")]


def mem_level() -> int | None:
    v = sh(["sysctl", "-n", "kern.memorystatus_level"]).strip()
    return int(v) if v.isdigit() else None


def swap() -> str:
    return sh(["sysctl", "-n", "vm.swapusage"]).strip()


def wait_quiet() -> dict:
    start = time.monotonic()
    while True:
        l1, fp = load1(), foreign()
        quiet = (l1 is not None and l1 <= LOAD_MAX) and not fp
        waited = time.monotonic() - start
        if quiet or waited >= LOAD_WAIT_S:
            return {"load1_before": l1, "foreign_before": fp,
                    "quiet_wait_s": round(waited, 1), "noisy": not quiet}
        time.sleep(POLL_S)


def clean_env(extra: dict) -> dict:
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(("BENDER", "JANET"))}
    env.update(extra)
    return env


def kill_children(pid: int) -> None:
    for c in sh(["pgrep", "-P", str(pid)]).split():
        kill_children(int(c))
        try:
            os.kill(int(c), signal.SIGKILL)
        except OSError:
            pass


def run_trial(arm: dict, n: int, rep: int, order: int, tag_suffix: str = "") -> dict:
    cmd = arm["argv"] + ([f'wave:main(["{n}"]),halt().'] if arm.get("erlang") else [str(n)])
    env = clean_env(arm.get("env", {}))
    pre = wait_quiet()
    stem = f"{n}-{arm['tag']}-r{rep}{tag_suffix}"
    out_p, err_p = LOGS / f"{stem}.stdout", LOGS / f"{stem}.stderr"
    started_at = dt.datetime.now().astimezone().isoformat(timespec="seconds")
    t0 = time.monotonic()
    reason, min_mem = None, mem_level()
    with open(out_p, "w") as fo, open(err_p, "w") as fe:
        p = subprocess.Popen(["/usr/bin/time", "-l", *cmd], cwd=str(REPO), env=env,
                             stdout=fo, stderr=fe, start_new_session=True)
        while p.poll() is None:
            lvl = mem_level()
            if lvl is not None:
                min_mem = lvl if min_mem is None else min(min_mem, lvl)
            if time.monotonic() - t0 > TIMEOUT_S:
                reason = "timeout"
            elif lvl is not None and lvl < MEM_GUARD_LEVEL:
                reason = "memory-guard"
            if reason:
                kill_children(p.pid)  # let /usr/bin/time report the killed child
                try:
                    p.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    os.killpg(p.pid, signal.SIGKILL)
                    p.wait()
                break
            try:
                p.wait(timeout=1.0)
            except subprocess.TimeoutExpired:
                pass
    wall_mon = time.monotonic() - t0
    out, err = out_p.read_text(errors="replace"), err_p.read_text(errors="replace")
    text = out + "\n" + err
    mr, mp = RE_RESULT.search(text), RE_PHASE.search(text)
    real, rss, foot = RE_REAL.search(err), RE_RSS.search(err), RE_FOOT.search(err)
    result = int(mr[1]) if mr else None
    # the runtime's own exit status as reported via time(1)
    m_sig = re.search(r"command terminated abnormally", err, re.I)
    row = {
        "n": n, "rep": rep, "order": order, "arm": arm["tag"], "argv": cmd,
        "env_set": arm.get("env", {}), "started_at": started_at, **pre,
        "exit": p.returncode, "termination": reason,
        "result": result, "correct": result == n,
        "spawn_ms": float(mp[1]) if mp else None,
        "wave_ms": float(mp[2]) if mp else None,
        "total_ms": float(mp[3]) if mp else None,
        "wall_s": float(real[1]) if real else round(wall_mon, 3),
        "wall_source": "time-l" if real else "runner-monotonic",
        "max_rss_bytes": int(rss[1]) if rss else None,
        "peak_footprint_bytes": int(foot[1]) if foot else None,
        "min_memorystatus_level": min_mem,
        "load1_after": load1(),
        "stderr_head": [l for l in err.splitlines()[:4]],
        "log_stdout": str(out_p.relative_to(HERE)), "log_stderr": str(err_p.relative_to(HERE)),
        "abnormal": bool(m_sig),
    }
    row["ok"] = p.returncode == 0 and reason is None and row["correct"]
    return row


def emit(row: dict) -> None:
    with open(TRIALS, "a") as f:
        f.write(json.dumps(row) + "\n")
    if row.get("skipped"):
        print(f"{row['arm']:<17} n={row['n']:<8} r{row['rep']} SKIPPED ({row['skipped']})", flush=True)
        return
    st = "OK" if row["ok"] else f"FAIL(exit={row['exit']},{row['termination']},result={row['result']})"
    tot = f"{row['total_ms']:.0f}" if row["total_ms"] is not None else "-"
    rss = f"{row['max_rss_bytes'] / 2**20:.0f}MiB" if row["max_rss_bytes"] else "-"
    flag = " NOISY" if row["noisy"] else ""
    print(f"{row['arm']:<17} n={row['n']:<8} r{row['rep']} total={tot:>8}ms wall={row['wall_s']:.2f}s "
          f"rss={rss} load={row['load1_before']} {st}{flag}", flush=True)


def ensure_artifacts() -> dict:
    notes = {}
    go_bin, go_src = CR / "wave-go", CR / "wave.go"
    if not go_bin.is_file() or go_bin.stat().st_mtime < go_src.stat().st_mtime:
        subprocess.run(["go", "build", "-o", str(go_bin), str(go_src)], check=True, cwd=str(CR))
        notes["go"] = "rebuilt"
    else:
        notes["go"] = "fresh"
    beam, erl = CR / "wave.beam", CR / "wave.erl"
    if not beam.is_file() or beam.stat().st_mtime < erl.stat().st_mtime:
        subprocess.run(["erlc", "-o", str(CR), str(erl)], check=True)
        notes["erlang"] = "recompiled"
    else:
        notes["erlang"] = "fresh"
    return notes


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--sizes", default=None, help="comma list; default: every arm's sizes")
    ap.add_argument("--arms", default=None, help="comma list of arm tags")
    ap.add_argument("--rerun-noisy", action="store_true")
    args = ap.parse_args()
    LOGS.mkdir(exist_ok=True)
    plan = arms()
    if args.arms:
        keep = set(args.arms.split(","))
        plan = [a for a in plan if a["tag"] in keep]

    meta = {"kind": "meta", "at": dt.datetime.now().astimezone().isoformat(timespec="seconds"),
            "artifacts": ensure_artifacts(), "swap_start": swap(), "mem_level_start": mem_level(),
            "rerun_noisy": args.rerun_noisy}
    with open(TRIALS, "a") as f:
        f.write(json.dumps(meta) + "\n")
    print(meta, flush=True)

    if args.rerun_noisy:
        rows = [json.loads(l) for l in TRIALS.read_text().splitlines() if l.strip()]
        done = {(r.get("rerun_of_n"), r.get("rerun_of_arm"), r.get("rerun_of_rep"))
                for r in rows if r.get("rerun_of_arm")}
        todo = [r for r in rows if r.get("kind") != "meta" and r.get("noisy")
                and not r.get("skipped") and not r.get("rerun_of_arm")
                and (r["n"], r["arm"], r["rep"]) not in done]
        by_tag = {a["tag"]: a for a in arms()}
        for i, r in enumerate(todo):
            row = run_trial(by_tag[r["arm"]], r["n"], r["rep"], i, "-rerun")
            row.update(rerun_of_n=r["n"], rerun_of_arm=r["arm"], rerun_of_rep=r["rep"])
            emit(row)
        print(f"swap_end: {swap()}")
        return 0

    sizes = sorted({s for a in plan for s in a["sizes"]})
    if args.sizes:
        sizes = [int(s) for s in args.sizes.split(",")]
    for n in sizes:
        here = [a for a in plan if n in a["sizes"]]
        dead: dict[str, str] = {}
        for rep in range(REPS):
            k = (rep * max(1, len(here) // REPS)) % max(1, len(here))
            order = here[k:] + here[:k]
            for i, a in enumerate(order):
                if a["tag"] in dead:
                    emit({"n": n, "rep": rep, "order": i, "arm": a["tag"], "ok": False,
                          "skipped": dead[a["tag"]], "noisy": False})
                    continue
                row = run_trial(a, n, rep, i)
                emit(row)
                if row["termination"] in ("timeout", "memory-guard"):
                    dead[a["tag"]] = f"rep {rep} hit {row['termination']} at this size"
    print(f"swap_end: {swap()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

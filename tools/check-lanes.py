#!/usr/bin/env python3
"""Run suites, examples and implicit lane shutdown with bounded child lifetimes.

Run from the repository root. Timing benchmarks must run separately, after this
matrix finishes. Keep all attempts by selecting a new --output directory.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import signal
import subprocess
import time

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--output", type=Path, required=True)
parser.add_argument("--modes", nargs="+", default=["default", "0", "2"])
parser.add_argument("--default-policy", choices=["off", "auto"], default="off",
                    help="expected unset-lane policy; auto verifies a proposed default-on flip")
parser.add_argument("--only", nargs="*", help="suite/example basenames for focused retries")
parser.add_argument("--density", action="store_true", help="include the 1M constructed-actor gate")
parser.add_argument("--timeout", type=float, default=180)
parser.add_argument("--env", nargs="*", default=[], metavar="KEY=VALUE",
                    help="variables set in every case after BENDER_*/JANET_* are cleared "
                         "(e.g. BENDER_GC_ARENA=1)")
args = parser.parse_args()
root = Path(__file__).resolve().parent.parent
os.chdir(root)
args.output.mkdir(parents=True, exist_ok=False)
base_env = {k: v for k, v in os.environ.items()
            if not k.startswith(("BENDER_", "JANET_"))}
for item in args.env:
    key, sep, value = item.partition("=")
    if not sep:
        parser.error("--env expects KEY=VALUE, got " + item)
    base_env[key] = value
provenance = {
    "revision": subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip(),
    "diff": subprocess.check_output(["git", "diff"], text=True),
    "binary_sha256": hashlib.sha256(Path("build/bender").read_bytes()).hexdigest(),
    "environment": "BENDER_* and JANET_* cleared; isolated AOT roots and caches",
    "extra_env": args.env,
    "modes": args.modes, "default_policy": args.default_policy, "timeout_s": args.timeout,
}
(args.output / "run.json").write_text(json.dumps(provenance, indent=2) + "\n")
records = []
for mode in args.modes:
    env = base_env.copy()
    if mode != "default":
        env["BENDER_LANES"] = mode
    for key, suffix in (("BENDER_AOT_TEST_ROOT", "aot"), ("XDG_CACHE_HOME", "cache")):
        directory = (root / "build" / "lane-checks" / args.output.name /
                     (mode + "-" + suffix)).resolve()
        directory.mkdir(parents=True, exist_ok=False)
        env[key] = str(directory)
    cases = [(p.name, ["./build/bender", str(p)])
             for p in sorted(Path("test").glob("suite*.ben"))]
    cases += [("example-" + p.name, ["./build/bender", "-k", str(p)])
              for p in sorted(Path("examples").glob("*.ben"))]
    cases += [("lane-stop-straggler", ["sh", "test/suite-lane-stop-straggler.sh"])]
    if args.density:
        cases += [("density", ["./build/bender", "test/lanes-1m-regression.ben"])]
    automatic = "(min 64 (max 1 (- (os/cpu-count) 1)))"
    default_count = automatic if args.default_policy == "auto" else "0"
    expected = default_count if mode == "default" else mode
    # A remote actor parked in recv must not pin the script after its root ends.
    # Single-VM mode has no lane pool to retire a parked actor; its control
    # case returns normally instead of requesting an unsupported local drain.
    expect_pool = mode != "0" and (mode != "default" or args.default_policy == "auto")
    park = " (proc/recv)" if expect_pool else ""
    code = ("(def ready (ev/thread-chan 1)) "
            f"(def p (proc/spawn (fn [] (ev/give ready :ready){park}))) "
            "(assert (= :ready (ev/take ready))) "
            f"(assert (= {expected} (proc/lanes))) "
            "(assert (= :core/proc (type p))) "
            "(assert (= (zero? (proc/lanes)) (zero? (proc/lane p)))) "
            "(print :implicit-exit-ok)")
    cases += [("implicit-exit", ["./build/bender", "-e", code])]
    unknown = set(args.only or []) - {name for name, _ in cases}
    if unknown:
        parser.error("unknown case(s): " + ", ".join(sorted(unknown)))
    for name, argv in cases:
        if args.only and name not in args.only:
            continue
        started = time.monotonic()
        child = subprocess.Popen(argv, env=env, stdout=subprocess.PIPE,
                                 stderr=subprocess.STDOUT, start_new_session=True)
        timed_out = False
        try:
            output = child.communicate(timeout=args.timeout)[0]
        except subprocess.TimeoutExpired:
            timed_out = True
            try:
                os.killpg(child.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            output = child.communicate(timeout=5)[0]
        log = args.output / (mode + "-" + name + ".log")
        log.write_bytes(output)
        marker_ok = (name != "implicit-exit" or b"implicit-exit-ok" in output)
        marker_ok &= (name != "density" or b"clean shutdown reached" in output)
        record = dict(mode=mode, name=name, argv=argv, exit=child.returncode,
                      timed_out=timed_out, wall_s=time.monotonic() - started,
                      log=str(log), environment={k: env[k] for k in
                      ("BENDER_AOT_TEST_ROOT", "XDG_CACHE_HOME", "BENDER_LANES")
                      if k in env}, marker_ok=marker_ok,
                      ok=child.returncode == 0 and not timed_out and marker_ok)
        records.append(record)
        with (args.output / "trials.jsonl").open("a") as journal:
            journal.write(json.dumps(record) + "\n")
        print(mode, name, "PASS" if record["ok"] else "FAIL", flush=True)
summary = dict(cases=len(records), passed=sum(r["ok"] for r in records),
               failures=[r for r in records if not r["ok"]])
(args.output / "summary.json").write_text(json.dumps(summary, indent=2) + "\n")
raise SystemExit(bool(summary["failures"]))

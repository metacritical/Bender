#!/usr/bin/env python3
"""AI-authored matched timing for the proven closed JIT fixture; prepare is unscored."""

import argparse
import json
import math
import os
from pathlib import Path
import platform
import re
import runpy
import statistics
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
PROBE = runpy.run_path(str(HERE / "run.py"))
REPO, BUILD, BASE, CLANG = (PROBE[k] for k in ("REPO", "BUILD", "BASE", "CLANG"))
require, sha = (PROBE[k] for k in ("require", "sha"))
PUBLIC = "615d485ed49aa3deb926a8fe8f25443a8d2917ab"
EXPECTED = int("3ffa519be5fbb345", 16)
WARM, CALLS, BLOCKS = 24, 128, 20
ARMS = ("stock", "off", "trampoline", "carry")
ORDERS = ((0, 1, 3, 2), (1, 2, 0, 3), (2, 3, 1, 0), (3, 0, 2, 1))
ENV = {"BENDER_LANES": "0", "BENDER_TIMESLICE": "1", "BENDER_NO_PROFILE": "1",
       "BENDER_NATIVE_EXECUTORS": "1", "BENDER_NATIVE_SCALAR_STRIPS": "1",
       "BENDER_NATIVE_S4": "0", "BENDER_SCHED_FAIRTICK": "61"}
PROOF_INPUTS = ("run.py", "runtime.inc", "probe.h", "host.c")


def write(path, value):
    with path.open("x") as file:
        json.dump(value, file, indent=2)
        file.write("\n")


def execute(cmd, commands=None):
    argv = list(map(str, cmd))
    if commands is not None:
        commands.append(argv)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "DYLD_", "LD_"))}
    p = subprocess.run(argv, cwd=REPO, env=env | ENV, capture_output=True, timeout=120)
    require(not p.returncode, f"{argv}: exit {p.returncode}\n{p.stderr.decode(errors='replace')}")
    return p.stdout


def artifact_paths(arm, out, receipt):
    if arm == "stock":
        return out / "stock-host", 0, out / receipt["stock_dso"]
    return out / "quiet-timed-host", ARMS.index(arm) - 1, out / receipt["quiet_dso"]


def sample(arm, out, receipt, warmups, calls, scored, commands=None):
    host, mode, dso = artifact_paths(arm, out, receipt)
    raw = execute((host, mode, dso, warmups, calls, "measure" if scored else "check"), commands)
    row = json.loads(raw)
    require(row == {
        "bits": f"{EXPECTED:016x}", "warmups": warmups, "calls": calls,
        "setup_ns": row["setup_ns"] if scored else 0, "batch_ns": row["batch_ns"] if scored else 0,
        "warm_checksum": f"{(EXPECTED * warmups) % (1 << 64):016x}",
        "checksum": f"{(EXPECTED * calls) % (1 << 64):016x}",
    } and (not scored or row["batch_ns"] > 0 and row["setup_ns"] > 0), f"invalid batch: {arm}: {row}")
    return row


def publication(commands):
    try:
        rev = execute(("git", "rev-parse", "--verify", f"{PUBLIC}^{{commit}}"), commands).decode().strip()
    except RuntimeError:
        return {"commit": PUBLIC, "status": "not available locally; not checked or certified"}
    paths = execute(("git", "diff", "--name-only", BASE, rev, "--", "src", "tools", "Makefile"),
                    commands).decode().splitlines()
    require(paths and "src/core/vm.c" in paths and "tools/native-scalar-strip.ben" in paths,
            "publication source divergence changed; review manually")
    return {"commit": rev, "status": "different runtime/emitter; not rebuilt or certified here",
            "different_paths": paths}


def replay_gate(replay, raw, emitted):
    report = json.loads((replay / "receipt.json").read_text())
    require(report["base"] == BASE and report["proof_input_sha256"] ==
            {name: sha(HERE / name) for name in PROOF_INPUTS}, "rebuild the differential with current proof sources")
    require(report["sha256"]["bender.c"] == sha(raw) and report["sha256"]["emitted.c"] == sha(emitted) and
            sha(emitted) == PROBE["EXACT_UNIT"], "replay used a different runtime or unit")
    runs = report["runs"]
    require(runs["off"]["physical_parks"] == 502 and runs["off"]["carry_parks"] == 0 and
            runs["trampoline"]["trampoline_parks"] == runs["carry"]["carry_parks"] == 494 and
            runs["carry"]["vm_entries"] == 9 and runs["carry"]["actual_validations"] == 503 and
            runs["mutation"]["failed_validation"] == 1 and all(
                runs[k]["collected"] == 1 for k in ("interrupt", "interrupt-due", "interrupt-retry")),
            "missing same-source positive or refusal gates")
    return report


def prepare(out, replay):
    out.mkdir(mode=0o700)
    commands = []
    execute(("git", "diff", "--quiet", BASE, "--", "src", "tools", "Makefile"), commands)
    raw, stock_runtime = BUILD / "c/bender.c", BUILD / "desktop-jit/runtime.o"
    emitted = replay / "emitted.c"
    report = replay_gate(replay, raw, emitted)
    include = replay / "include"
    require(sha(include / "probe.h") == sha(HERE / "probe.h"), "stale replay header")
    compile_unit = PROBE["REPLAY"]["compile_unit"]
    original = emitted.read_bytes()
    q_source, s_source = out / "quiet-unit.c", out / "stock-unit.c"
    q_source.write_bytes(PROBE["executor"](original, timed=True))
    s_source.write_bytes(b"#define BENDER_NATIVE_TELEMETRY 0\n" + original + PROBE["REPLAY"]["EXPORT"])
    q_dso, s_dso = (compile_unit(p.read_bytes(), out, include) for p in (q_source, s_source))
    scratch = out / "runtime-quiet-timed.c"
    scratch.write_text(PROBE["runtime"](raw.read_text(), timed=True))
    q_host, s_host = out / "quiet-timed-host", out / "stock-host"
    flags = ("-std=c99", "-O2", "-fno-fast-math", "-ffp-contract=off", "-fwrapv", "-fno-math-errno",
             "-fno-trapping-math", "-fvisibility=hidden", "-fPIC", "-DBENDER_NATIVE_EXECUTORS",
             "-UNDEBUG", "-I", include, "-I", REPO / "src/core", "-I", HERE)
    for name, extra, runtime in ((q_host, ("-DQT_TIMED",), scratch), (s_host, ("-DQT_STOCK",), stock_runtime)):
        execute((CLANG, *flags, *extra, HERE / "timed-host.c", runtime,
                 "-Wl,-export_dynamic", "-lm", "-lpthread", "-o", name), commands)
    forbidden = rb"_qt_(?:record|parks|nparks|before_last|before_retry|ack|inject|failed|restored|report|vm_entries|trampoline_entries|switch_|epoch_proofs|actual_validations|refused|collected)|_nx_1_(?:entries|ops|edges|vmexits|conts|fallbacks|retired)|_quiet_unit_stats"
    for path in q_dso, s_dso, q_host, s_host:
        nm = execute(("/usr/bin/nm", "-a", path), commands)
        require(not re.search(forbidden, nm) and (b"_qt_terminal" in nm) == (path in (q_dso, q_host)),
                f"{path}: timed binary has a witness or wrong linkage")
    for name, path in (("quiet", q_dso), ("stock", s_dso)):
        require(execute(("/usr/bin/nm", "-gUj", path), commands).split() == [b"_desktop_jit_unit"],
                "unexpected timing DSO exports")
        (out / f"{name}.arm64.txt").write_bytes(execute(("/usr/bin/otool", "-tvV", path), commands))
    receipt = {
        "authorship": "AI-authored warm-only desktop JIT timing harness under user direction",
        "status": "prepared; no timing samples",
        "base": BASE,
        "publication_comparison": publication(commands),
        "platform": platform.platform(),
        "compiler": execute((CLANG, "--version"), commands).decode().strip(),
        "settings": ENV,
        "replay": {"path": str(replay), "receipt_sha256": sha(replay / "receipt.json"),
                   "logical_trace_sha256": report["logical_trace_sha256"]["carry"]},
        "quiet_dso": str(q_dso.relative_to(out)),
        "stock_dso": str(s_dso.relative_to(out)),
        "production_runtime_sha256": sha(stock_runtime),
        "artifact_sha256": {str(p.relative_to(out)): sha(p) for p in
                            (q_dso, s_dso, q_host, s_host, q_source, s_source, scratch)},
    }
    receipt["untimed_repeated_call_gate"] = {
        arm: sample(arm, out, receipt, 8, 65, False, commands) for arm in ARMS}
    receipt["commands"] = commands
    write(out / "build-receipt.json", receipt)
    print(out / "build-receipt.json")


def paired(blocks, numerator, denominator):
    logs = [math.log(row["arms"][numerator]["batch_ns"] / row["arms"][denominator]["batch_ns"]) for row in blocks]
    mid = statistics.mean(logs)
    # Two-sided Student-t, df=19. Blocks, not individual calls, are replicates.
    half = 2.093024 * statistics.stdev(logs) / math.sqrt(len(logs))
    return {"ratio": math.exp(mid), "exploratory_95pct": [math.exp(mid - half), math.exp(mid + half)]}


def score(out):
    manifest = out / "build-receipt.json"
    require(not (out / "timing-receipt.json").exists(), "timing receipt already exists")
    build = json.loads(manifest.read_text())
    require(build["status"] == "prepared; no timing samples" and
            all(sha(out / loc) == hash_ for loc, hash_ in build["artifact_sha256"].items()) and
            set(build["untimed_repeated_call_gate"]) == set(ARMS), "timing build or gates changed")
    blocks = []
    commands = []
    for i in range(BLOCKS):
        order = [ARMS[j] for j in ORDERS[i % len(ORDERS)]]
        blocks.append({"order": order, "arms": {
            arm: sample(arm, out, build, WARM, CALLS, True, commands) for arm in order}})
    receipt = {
        "authorship": build["authorship"],
        "metric": "warm elapsed ns per repeated 100k invocation (fresh fiber, normal scheduler, exact output checks)",
        "setup_metric": "VM/fixture/descriptor initialization after exec; excludes compiler and warmups",
        "build_receipt_sha256": sha(manifest),
        "calls_per_arm_per_block": CALLS,
        "warmups_per_arm_per_block": WARM,
        "blocks": blocks,
        "median_ns_per_call": {a: statistics.median(b["arms"][a]["batch_ns"] / CALLS for b in blocks) for a in ARMS},
        "median_setup_ns": {a: statistics.median(b["arms"][a]["setup_ns"] for b in blocks) for a in ARMS},
        "paired": {f"{a}/{b}": paired(blocks, a, b) for a, b in
                   (("off", "stock"), ("trampoline", "stock"), ("carry", "stock"),
                    ("trampoline", "off"), ("carry", "off"), ("carry", "trampoline"))},
        "commands": commands,
    }
    path = out / "timing-receipt.json"
    write(path, receipt)
    print(json.dumps({k: receipt[k] for k in ("median_ns_per_call", "median_setup_ns", "paired")}, indent=2))
    print(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    actions = parser.add_subparsers(dest="mode", required=True)
    builder = actions.add_parser("prepare")
    builder.add_argument("--replay", type=Path, required=True)
    builder.add_argument("--out", type=Path)
    runner = actions.add_parser("score")
    runner.add_argument("--out", type=Path, required=True)
    runner.add_argument("--go", action="store_true", help="explicit coordination authorization to score")
    args = parser.parse_args()
    require(platform.system() == "Darwin" and platform.machine() == "arm64", "requires macOS/arm64")
    if args.mode == "prepare":
        if args.out:
            prepare(args.out.resolve(), args.replay.resolve())
        else:
            root = Path(tempfile.mkdtemp(prefix="quiet-timing-", dir=BUILD))
            print(f"scratch: {root}", flush=True)
            prepare(root / "build", args.replay.resolve())
    else:
        require(args.go, "run unscored prepare first and obtain explicit GO before timing")
        score(args.out.resolve())


if __name__ == "__main__":
    main()

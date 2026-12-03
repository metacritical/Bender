"""AI-authored ordered matrix call-amortization differential and paired timing."""

import argparse
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import platform
import re
import shlex
from statistics import median
import struct

import normal
from normal_check import exact, inspect_records
from panel_build import load_transform
import small
from small_check import ROW_OFFSETS, SUITE, compare, helpers
from small_diag import METRICS, aot, line, sha, spawn

HERE = small.HERE
REPO = small.REPO
ACTUAL_PRODUCTS = 21_000_000
FP_WITNESS_PRODUCTS = 52
ORIGINAL = "original"
AMORTIZED = "amortized"
COARSE = "NEVER-SCORED-coarse-64"
WORKSPACES = "amortized-plus-workspaces"
FLAGS = {
    ORIGINAL: "",
    AMORTIZED: "-DSMALL_MATRIX_AMORTIZE",
    COARSE: "-DSMALL_MATRIX_AMORTIZE -DSMALL_MATRIX_COARSE_SENSITIVITY",
}
CROSSINGS = (
    "async_checks", "async_denials", "max_between_interrupt_checks", "transactions",
    "sampled_transactions", "sampled_windows", "sampled_window_ns", "timer_calibration_ns",
)
SENSITIVITY = "Sensitivity only, changes accounting, not a candidate, never scored."


def transform(source: str) -> str:
    """Select the opt-in metered bundle in the full-suite panel only."""
    return small.replace_once(source, r'"BENDER_SMALL_MATRIX_MODULE"',
                              '"BENDER_AMORTIZED_MATRIX_MODULE"')


def two_samples(stdout):
    def ints(tag, keys):
        return dict(zip(keys, map(int, line(stdout, tag).split(",")), strict=True))
    return ints("metrics", METRICS) | ints("crossings", CROSSINGS)


def env_module(env, path):
    return {**env, "BENDER_SMALL_MATRIX_MODULE": str(path)}


def modules(root, arm, cc, with_clocks):
    flags = FLAGS[arm]
    probe = "-DSMALL_MATRIX_PROBE -DSMALL_MATRIX_CROSSINGS_PROBE"
    configs = {"plain": flags, "probe": f"{flags} {probe}"}
    if with_clocks:
        configs["clock"] = f"{flags} {probe} -D_POSIX_C_SOURCE=200809L -DSMALL_MATRIX_CLOCK"
    paths = {key: root / f"{arm}-{key}.so" for key in configs}
    for key, cflags in configs.items():
        small.build_module(paths[key], cc, cflags)
    return paths


def image(root, name, source, bender, cc, env, wanted):
    script = root / f"{name}.ben"
    script.write_text(source)
    cmd, ids = aot(script, root / name, bender, cc, env, wanted)
    return cmd, dict(source_sha256=sha(script), aot_sha256=sha(cmd[0]), executor_ids=ids)


def check_census(work, products, arm):
    if work["products"] != products or work["max_between_interrupt_checks"] != 20:
        raise ValueError(f"{arm}: work or interrupt-check interval changed: {work}")
    if arm != COARSE and work["charged"] != products:
        raise ValueError(f"{arm}: lost product credits: {work}")
    if arm == AMORTIZED or arm == WORKSPACES:
        if not (128 < work["max_call"] <= 199 and work["reservations"] <= work["calls"]
                and work["async_checks"] > 0):
            raise ValueError(f"{arm}: did not reach the actual quantum clamp: {work}")
    elif arm == ORIGINAL and work["max_call"] != 128:
        raise ValueError(f"{arm}: original call cap changed: {work}")
    elif arm == COARSE and not (0 < work["charged"] < products // 50):
        raise ValueError(f"{arm}: coarse policy did not activate: {work}")


def run_proof(root, arm, commands, ids, ref, fair, env, module):
    trace = root / f"{arm}.bin"
    settings = {**env_module(env, module), "BENDER_SMALL_MATRIX_TRACE": str(trace),
                "BENDER_MATRIX_CALL_PROOF_IDS": ",".join(map(str, ids.values())),
                "BENDER_SMALL_MATRIX_CANDIDATE": "1"}
    stdout = spawn(commands, env=settings)
    work = two_samples(stdout)
    compare(ref, trace)
    check_census(work, ACTUAL_PRODUCTS + FP_WITNESS_PRODUCTS, arm)
    entries = {int(i): int(n) for i, n in re.findall(r"(?m)^executor,(\d+),(\d+)$", stdout)}
    if not all(entries.get(i, 0) > 0 for i in ids.values()):
        raise ValueError(f"{arm}: no actual executor entries for {ids}: {entries}")
    peer_resumes = (None if arm == COARSE else int(line(
        spawn(fair, env=settings), "scheduler-resumes")))
    return dict(trace_sha256=sha(trace), census=work, peer_witness_resumes=peer_resumes,
                native_entries={name: entries[i] for name, i in ids.items()})


def paired(arms, count, run):
    blocks = []
    a, b = arms
    for i in range(count):
        order = arms if i % 2 == 0 else arms[::-1]
        block = {arm: run(arm) for arm in order}
        blocks.append(dict(order=order, samples=block))
    ratios = [row["samples"][b]["ms"] / row["samples"][a]["ms"] for row in blocks]
    return dict(blocks=blocks, median_ms={
        arm: median(row["samples"][arm]["ms"] for row in blocks) for arm in arms
    }, median_paired_ratio=median(ratios), wins=sum(x < 1 for x in ratios),
        median_tasks={arm: median(row["samples"][arm]["tasks"] for row in blocks) for arm in arms})


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("output", type=Path, help="new output directory")
    ap.add_argument("--bender", type=Path, default=REPO / "build/bender")
    ap.add_argument("--cc", default=os.getenv("CC", "cc"))
    ap.add_argument("--pairs", type=int, default=0, help="positive even for matrix-only timing; 0 is proof only")
    ap.add_argument("--clock-pairs", type=int, default=4, help="separate instrumented pairs if timing")
    ap.add_argument("--workspaces", action="store_true", help="test the combined arm if fixed metering wins")
    ap.add_argument("--sensitivity", action="store_true", help="write a separate never-scored coarse policy receipt")
    opts = ap.parse_args()
    if opts.pairs < 0 or opts.pairs % 2 or opts.clock_pairs < 2 or opts.clock_pairs % 2:
        ap.error("pair counts must be even: --pairs >= 0 and --clock-pairs >= 2")
    root, bender = opts.output.resolve(), opts.bender.resolve()
    root.mkdir(parents=True, mode=0o700)
    (root / "tmp").mkdir()
    archive = bender.parent / "libbender.a"
    runtime_hash = sha(archive)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_TIMESLICE="1", BENDER_NO_PROFILE="1", BENDER_NATIVE_EXECUTORS="1",
               BENDER_NATIVE_SCALAR_STRIPS="1", BENDER_NATIVE_TVEC="1",
               XDG_CACHE_HOME=str(root / "cache"), TMPDIR=str(root / "tmp"))
    normal_path = root / "normal.so"
    normal.build_module(normal_path, opts.cc)
    env["BENDER_NORMAL_PREP_MODULE"] = str(normal_path)
    paths = {arm: modules(root, arm, opts.cc, bool(opts.pairs))
             for arm in (ORIGINAL, AMORTIZED)}
    paths[WORKSPACES] = paths[AMORTIZED]
    async_dso = root / "async-settlement-fixture.so"
    small.build_module(async_dso, opts.cc, FLAGS[AMORTIZED] + " -DSMALL_MATRIX_TEST_ASYNC")
    async_script = root / "async-settlement.ben"
    async_script.write_text("""\
(def module (native (os/getenv "BENDER_SMALL_MATRIX_MODULE")))
(def witness (get-in module ['test-async-settlement :value]))
(assert (= 20 (witness)))
""")
    spawn([bender, async_script], env=env_module(env, async_dso))

    canonical = SUITE.read_text()
    row = spawn(["patch", "-s", "-f", "-F", "0", "-o", "-", SUITE, ROW_OFFSETS])
    base = normal.transform(small.transform(row))
    ref_source, ref = root / "oracle.ben", root / "oracle.bin"
    ref_source.write_text(exact(canonical))
    spawn([bender, ref_source], env={**env, "BENDER_NATIVE_EXECUTORS": "0",
                                    "BENDER_SMALL_MATRIX_TRACE": str(ref)})
    oracle = inspect_records(ref)
    result = struct.unpack("<d", dict(oracle)["stats.return"])[0]
    timer = (HERE / "matrix-calls.ben").read_text().replace("MATRIX_EXPECTED_RESULT", repr(result))
    stats = """
(def matrix-counter (get-in small-matrix-env ['diagnostics :value]))
(def crossings-counter (get-in small-matrix-env ['crossings :value]))
(printf "metrics,%s" (string/join (map string (matrix-counter false)) ","))
(printf "crossings,%s" (string/join (map string (crossings-counter false)) ","))
(def env-for-stats (curenv))
(def executor-stats (assert (or (get-in env-for-stats ['native/executor-stats :value])
                               (get-in env-for-stats ['executor-stats :value]))))
(each id (string/split "," (os/getenv "BENDER_MATRIX_CALL_PROOF_IDS"))
  (printf "executor,%s,%d" id ((executor-stats (scan-number id)) 0)))
"""
    fair = (HERE / "small-fair.ben").read_text()
    fair = small.replace_once(fair, r"^\(def task ", """\
(def tasks-before (get-in (proc/lanes-stats) [:lanes 0 :tasks-run]))
(def task """)
    fair = small.replace_once(fair, r"^\(def \[status target\] \(ev/take supervisor\)\)$", """\
(def [status target] (ev/take supervisor))
(def requeues (- (get-in (proc/lanes-stats) [:lanes 0 :tasks-run]) tasks-before))
(assert (> requeues 30) "expected actual scheduler resumes")
(printf "scheduler-resumes,%d" requeues)""")
    fair_cmd, fair_receipt = image(root, "fair-aot", (HERE / "small.ben").read_text() + "\n" + fair,
                                    bender, opts.cc, env, ["matmul!"])
    targets = ["randmatstat", "gram!", "matmul!"]
    cmd, proof_receipt = image(root, "exact-aot", exact(base) + stats, bender, opts.cc, env, targets)
    ids = proof_receipt["executor_ids"]
    proof = {arm: run_proof(root, arm, cmd, ids, ref, fair_cmd, env, paths[arm]["probe"])
             for arm in (ORIGINAL, AMORTIZED)}
    receipt = dict(schema=1, authorship="AI-authored matrix-only unscored diagnostic",
                   base_git=spawn(["git", "rev-parse", "HEAD"]).strip(),
                   utc=datetime.now(timezone.utc).isoformat(), machine=platform.machine(),
                   compiler=spawn([*shlex.split(opts.cc), "--version"]).splitlines()[0],
                   runtime_archive_sha256=runtime_hash, bender_sha256=sha(bender),
                   normal_module_sha256=sha(normal_path), reference=dict(records=len(oracle),
                   trace_sha256=sha(ref), matrix_statistics=result), fair=fair_receipt, proof=proof,
                   async_settlement=dict(products_before_interrupt=20, exact_debit=20,
                                         products_when_pending_at_entry=0, fixture_sha256=sha(async_dso)),
                   arm_cflags={arm: FLAGS[arm] for arm in (ORIGINAL, AMORTIZED)},
                   modules={arm: {mode: sha(path) for mode, path in paths[arm].items()}
                            for arm in (ORIGINAL, AMORTIZED)}, exact_aot=proof_receipt)
    print(f"{len(oracle)} records and exact per-product charging verified", flush=True)

    time_cmds = {}

    def install_timer(arm, source):
        time_cmds[arm], timing = image(root, f"{arm}-time-aot", helpers(source) + timer, bender, opts.cc,
                                       env, ["randmatstat", "gram!", "matmul!"])
        return timing

    def sample(arm, mode="plain"):
        stdout = spawn(time_cmds[arm], env=env_module(env, paths[arm][mode]))
        seconds, tasks, polls, minors = line(stdout, "sample").split(",")
        row = dict(ms=float(seconds) * 1000, tasks=int(tasks), polls=int(polls), minors=int(minors))
        if mode == "clock":
            work = two_samples(stdout)
            check_census(work, ACTUAL_PRODUCTS, arm)
            floor = work["timer_calibration_ns"] / 8192
            transaction = work["sampled_window_ns"] / work["sampled_transactions"]
            row.update(census=work, inclusive_c_ns_per_call=work["instrumented_c_ns"] / work["calls"],
                       inclusive_c_ns_per_reservation=work["instrumented_c_ns"] / work["reservations"],
                       raw_ns_per_reservation_transaction=transaction,
                       calibrated_ns_per_reservation_transaction=max(0, transaction -
                           floor * work["sampled_windows"] / work["sampled_transactions"]),
                       timer_window_floor_ns=floor)
        return row

    def paired_met(arms, n, mode):
        report = paired(arms, n, lambda arm: sample(arm, mode))
        a, b = arms
        for row in report["blocks"]:
            t = row["samples"]
            if not 0.95 <= t[b]["tasks"] / t[a]["tasks"] <= 1.05:
                raise ValueError("metered arms lost scheduler turns despite the product ledger")
        return report

    if opts.pairs:
        receipt["timed_image"] = install_timer(ORIGINAL, base)
        time_cmds[AMORTIZED] = time_cmds[ORIGINAL]  # The same binary, just a different DSO.
        receipt["load_start"] = os.getloadavg()
        receipt["paired"] = paired_met((ORIGINAL, AMORTIZED), opts.pairs, "plain")
        receipt["instrumented_pairs"] = paired_met((ORIGINAL, AMORTIZED), opts.clock_pairs, "clock")
        receipt["load_end"] = os.getloadavg()
    if opts.workspaces and (not opts.pairs or receipt["paired"]["median_paired_ratio"] < 1.0):
        combined = load_transform(HERE / "reuse-products.py")(base)
        combined_cmd, details = image(root, "workspaces-exact-aot", exact(combined) + stats,
                                      bender, opts.cc, env, targets)
        reuse = run_proof(root, WORKSPACES, combined_cmd, details["executor_ids"], ref, fair_cmd,
                          env, paths[WORKSPACES]["probe"])
        receipt["workspaces"] = dict(exact_aot=details, proof=reuse)
        if opts.pairs:
            receipt["workspaces"]["timed_image"] = install_timer(WORKSPACES, combined)
            receipt["workspaces"]["paired"] = paired_met((AMORTIZED, WORKSPACES), opts.pairs, "plain")
    if opts.sensitivity:
        paths[COARSE] = modules(root, COARSE, opts.cc, False)
        sensitivity = dict(label=SENSITIVITY, flags=FLAGS[COARSE], runtime_archive_sha256=runtime_hash,
                           modules={mode: sha(path) for mode, path in paths[COARSE].items()},
                           proof=run_proof(root, COARSE, cmd, ids, ref, fair_cmd, env, paths[COARSE]["probe"]))
        if opts.pairs:
            time_cmds[COARSE] = time_cmds[AMORTIZED]
            sensitivity["timed_image"] = receipt["timed_image"]
            sensitivity["paired"] = paired((AMORTIZED, COARSE), opts.pairs, sample)
        (root / "matrix-calls-SENSITIVITY-NEVER-SCORE.json").write_text(json.dumps(sensitivity, indent=2) + "\n")
    if sha(archive) != runtime_hash:
        raise ValueError("runtime archive changed during the test")
    (root / "matrix-calls.json").write_text(json.dumps(receipt, indent=2) + "\n")
    print(receipt.get("paired", {}).get("median_ms", "proof only"))


if __name__ == "__main__":
    main()

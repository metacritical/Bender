"""AI-authored offline validator and CSV export for the linked-copy diagnostic."""
import argparse
import csv
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import statistics

import wpo_jit_report


SWITCH = "BENDER_JIT_LINKED_COPY"
ARMS = {"disabled": "0", "enabled": "1"}
PROFILE = r"J1:[0-9a-f]{32}(?::[0-9a-f]+)*\."
TIMER = "elapsed milliseconds via time.perf_counter_ns (including process startup and I/O)"
HEADER = ("revision", "case", "panel", "args", "block", "position", "linked_copy", "elapsed_ms",
          "unscored_reason", "paired_winner", "binary_sha256", "profile_sha256", "expected_sha256",
          "stdin_sha256", "linked_copy_sites", "launcher_jit_entries", "launcher_linked_entries",
          "launcher_linked_iterations", "joint_jit_entries", "joint_linked_entries",
          "joint_linked_iterations", "joint_native_entries", "joint_native_ops", "joint_retired",
          "joint_branch_hits")
NATIVE_COUNTERS = ("native_entries", "native_ops", "retired", "branch_hits")


def pair_order(i):
    return tuple(ARMS) if i % 2 == 0 else tuple(reversed(ARMS))


def linked_counts(probe, sites):
    totals = wpo_jit_report.copy_counts(probe, enabled=True)
    return wpo_jit_report.linked_copy_counts(probe, totals, sites)


def pair_reason(probes, build, joint_records, context):
    if set(probes) != set(ARMS):
        raise ValueError(f"{context}: missing independent linked-pair probes")
    sites = build["linked_copy_sites"]
    for arm, evidence in probes.items():
        for label, records in (("launcher", build["records"]), ("joint", joint_records)):
            probe = evidence[label]
            wpo_jit_report.validate_jit(probe, f"{context}/{arm}/{label}", records)
            linked = linked_counts(probe, sites)
            if arm == "disabled" and linked != (0, 0):
                raise ValueError(f"{context}: disabled linked-pair probe completed linked copies")
        work = evidence["work"]
        if (any(type(work[key]) is not int or work[key] < 0 for key in NATIVE_COUNTERS)
                or (work["branch_hits"] and not build["branch_sites"])):
            raise ValueError(f"{context}/{arm}: invalid linked-pair native counters")
    if not sites:
        return "no linked sites in the trained native image"
    if not all(linked_counts(probes["enabled"][label], sites)[0] for label in ("launcher", "joint")):
        return "no completed linked copies in both enabled probes"
    if not build["accepted"] or not all(probes[arm]["work"][key] for arm in ARMS for key in NATIVE_COUNTERS):
        return "no confirmed profile-guided native work in both joint probes"
    return ""


def pair_summary(blocks, reason):
    if reason:
        return {}, {}
    medians = {arm: statistics.median(block[arm] for block in blocks) for arm in ARMS}
    wins = {arm: sum(block[arm] < block[other] for block in blocks)
            for arm, other in (("enabled", "disabled"), ("disabled", "enabled"))}
    return medians, wins


def is_digest(value):
    return isinstance(value, str) and re.fullmatch(r"[0-9a-f]{64}", value) is not None


def validate_execution(execution, case, workload):
    base = PurePosixPath(execution["cwd"])
    if not base.is_absolute() or base.name != workload or str(base) != execution["cwd"]:
        raise ValueError(f"{workload}: unexpected linked-pair working directory")
    build = case["builds"]["trained"]
    binaries = execution["binaries"]
    if (binaries != {"launcher": build["binary"], "joint": build["telemetry"]}
            or not all(is_digest(value) for value in (*binaries.values(), case["source"]))):
        raise ValueError(f"{workload}: linked-pair binaries differ from the trained build")
    profiles = execution["profiles"]
    for label, record in (("launcher", build), ("joint", case["joint_training"])):
        profile = profiles[label]
        if (not re.fullmatch(PROFILE, profile) or profile.count(":") - 1 != record["records"]
                or hashlib.sha256(profile.encode()).hexdigest() != record["profile_sha256"]):
            raise ValueError(f"{workload}/{label}: linked-pair profile differs from training")
    if sorted(profiles["launcher"][:-1].split(":")[2:]) != sorted(profiles["joint"][:-1].split(":")[2:]):
        raise ValueError(f"{workload}: inconsistent linked-pair training shapes")
    stdin = execution["stdin"]
    if "stdin" in case:
        size = str(max(map(int, case["stdin"])))
        correct_stdin = (stdin["path"] == str(base / "input.fa")
                         and is_digest(stdin["sha256"]) and stdin["sha256"] == case["stdin"][size])
    else:
        correct_stdin = stdin == {"path": "/dev/null", "sha256": None}
    if not correct_stdin:
        raise ValueError(f"{workload}: linked-pair stdin differs from the held-out input")
    env = execution["env"]
    required = dict(LC_ALL="C", XDG_CACHE_HOME=str(base / "cache"), BENDER_JIT="on",
                    BENDER_AUTO_PGO_MIN_CALLS="1", BENDER_NO_PROFILE="1", BENDER_NUM_THREADS="1",
                    BENDER_LANES="0", BENDER_JIT_LOOPS="1", BENDER_JIT_INDEXED="1",
                    BENDER_JIT_VECTOR_UPDATE="1", BENDER_JIT_CAPTURE_BOUND="1", BENDER_JIT_ARRAY_COPY="1")
    paths = {key: PurePosixPath(env[key]) for key in ("BENDER_PATH", "BENDER_TOOLS")}
    if (env != dict(required, **{key: str(path) for key, path in paths.items()})
            or not paths["BENDER_PATH"].is_absolute() or paths["BENDER_PATH"].name != "lib"
            or paths["BENDER_TOOLS"] != paths["BENDER_PATH"].parent / "tools"):
        raise ValueError(f"{workload}: invalid shared linked-pair environment")
    return base


def validate_panel(panel, data, base, label, rounds):
    expected, args = data["expected"], data["args"]
    if (not is_digest(expected) or panel["expected"] != expected or panel["args"] != args
            or not isinstance(args, list) or any(not isinstance(arg, str) for arg in args)):
        raise ValueError(f"{label}: linked-pair inputs differ from the held-out panel")
    if panel["commands"] != {"launcher": [str(base / "trained"), *args],
                             "joint": [str(base / "trained.probe"), *args]}:
        raise ValueError(f"{label}: linked-pair commands differ from the trained launchers")
    if panel["probe_env"] != {
            "launcher": {"BENDER_JIT_REPORT": "1"},
            "joint": {"BENDER_JIT_REPORT": "1", "WPO_JOINT_REPORT": str(base / f"linked-pairs.{label}.work.json")}}:
        raise ValueError(f"{label}: unexpected linked-pair probe options")
    blocks = panel["blocks_ms"]
    if len(blocks) != rounds or len(data["blocks_ms"]) != rounds:
        raise ValueError(f"{label}: incomplete linked-pair blocks")
    for i, block in enumerate(blocks):
        if tuple(block) != pair_order(i):
            raise ValueError(f"{label}: linked-pair order mismatch in block {i + 1}")
        if not all(type(ms) in (float, int) and 0 < ms < float("inf") for ms in block.values()):
            raise ValueError(f"{label}: invalid linked-pair timing")


def rows(report):
    try:
        yield from checked_rows(report)
    except (KeyError, TypeError) as exc:
        raise ValueError(f"incomplete or malformed linked-pair report: {exc}") from exc


def checked_rows(report):
    # Validate the whole report, including every non-pair arm and panel.
    for _ in wpo_jit_report.rows(report):
        pass
    config = report["linked_pairs"]
    options = config["options"]
    rounds = options["blocks"]
    command = config["command"]
    if (config["verified"] is not True or config["timer"] != TIMER
            or config["switch"] != SWITCH or config["values"] != ARMS
            or not isinstance(command, list) or len(command) < 2
            or any(not isinstance(part, str) or not part for part in command)
            or any(options[key] is not True for key in ("array_copy", "linked_copy", "linked_pairs"))
            or type(rounds) is not int or rounds < 6 or rounds % 6
            or options["workloads"] != list(report["cases"])):
        raise ValueError("invalid linked-pair benchmark options")
    for workload, case in report["cases"].items():
        if not case["array_copy"] or not case["linked_copy"] or "linked_pair_error" in case:
            raise ValueError(f"{workload}: incomplete linked-pair run")
        execution = case["linked_pair_execution"]
        base = validate_execution(execution, case, workload)
        build = case["builds"]["trained"]
        sites = build["linked_copy_sites"]
        for label, data in case["panels"].items():
            panel = data["linked_pairs"]
            validate_panel(panel, data, base, label, rounds)
            probes = panel["probes"]
            reason = pair_reason(probes, build, case["joint_training"]["records"], f"{workload}/{label}")
            medians, wins = pair_summary(panel["blocks_ms"], reason)
            if (panel["unscored"] != reason or panel["median_ms"] != medians or panel["wins"] != wins
                    or any(type(ms) not in (int, float) for ms in panel["median_ms"].values())
                    or any(type(count) is not int for count in panel["wins"].values())):
                raise ValueError(f"{workload}/{label}: inconsistent linked-pair scoring or wins")
            stdin_hash = execution["stdin"]["sha256"]
            args = " ".join(panel["args"]) if not stdin_hash else "stdin:" + str(max(map(int, case["stdin"])))
            for i, block in enumerate(panel["blocks_ms"], 1):
                winner = min(block, key=block.get) if not reason and len(set(block.values())) > 1 else ""
                for position, (arm, ms) in enumerate(block.items(), 1):
                    evidence = probes[arm]
                    launcher, joint = evidence["launcher"], evidence["joint"]
                    yield (report["revision"], workload, label, args, i, position, ARMS[arm],
                           f"{ms:.6f}", reason, winner, build["binary"], build["profile_sha256"],
                           data["expected"], stdin_hash or "", sites,
                           launcher["entries"], *linked_counts(launcher, sites),
                           joint["entries"], *linked_counts(joint, sites),
                           *(evidence["work"][key] for key in NATIVE_COUNTERS))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("report", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    try:
        samples = list(rows(json.loads(args.report.read_text())))
    except ValueError as exc:
        parser.error(str(exc))
    with args.output.open("x", newline="") as dest:
        writer = csv.writer(dest, lineterminator="\n")
        writer.writerow(HEADER)
        writer.writerows(samples)
    print(f"Verified {len(samples)} linked-pair launches, {sum(bool(row[8]) for row in samples)} unscored")


if __name__ == "__main__":
    main()

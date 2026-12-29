"""AI-authored offline validation for the four-arm loop-array experiment."""
import argparse
import csv
import itertools
import json
from pathlib import Path
import re
import statistics

from wpo_layout import KERNEL, WORKLOADS, require


MULTI_HEADER = "BENDER_WPO_LOOP_MULTI_HEADER"
NESTED_SOURCE = "layout-nested.ben"
NESTED_DRIVER = "layout-nested-driver.ben"
PARTIAL_LENGTHS = {"0", "1", "3", "5", "6", "9"}


def valid_bits(bits):
    return isinstance(bits, str) and re.fullmatch("[0-9a-f]{16}", bits) is not None


def nested_experiment(report):
    nested = report.get("multi_header", False)
    require(type(nested) is bool, "invalid multi_header flag")
    builds = report["builds"]
    sources = report.get("source_sha256", {})
    if nested:
        require(report.get("local_frame") is True and report.get("poll_view") is False,
                "wrong nested experiment")
        require(all(isinstance(sources.get(name), str) and re.fullmatch("[0-9a-f]{64}", sources[name])
                    for name in (NESTED_SOURCE, NESTED_DRIVER)), "missing nested source hashes")
        argv = builds.get("c", {}).get("argv", ())
        require(argv[1:-3] == ["-std=c11", "-O3", "-fno-fast-math", "-ffp-contract=off",
                                "-DLAYOUT_INDEXED", "-DLAYOUT_NESTED"]
                and Path(argv[-3]).parts[-3:] == ("bench", "aot-loops", "layout.c")
                and argv[-2] == "-o" and Path(argv[-1]).name == "c", "wrong nested C build")
        return True

    # An absent flag is normal for old reports. Nested evidence must not be
    # accepted under that historical validation path.
    require(NESTED_SOURCE not in sources and NESTED_DRIVER not in sources, "undeclared nested sources")
    require("partial_groups" not in report, "undeclared nested partial groups")
    for label, build in builds.items():
        env = build.get("environment", {})
        argv = build.get("argv", ())
        nested_baseline = (label in ("off", "probe-off")
                           and env.get("BENDER_WPO_LOOP_ARRAY") == env.get("BENDER_WPO_LOOP_INDEX_REUSE") == "1")
        require(not (nested_baseline or "loop_polls" in build or "backedge_pcs" in build
                     or env.get(MULTI_HEADER, "0") != "0"
                     or "-DLAYOUT_NESTED" in argv or any(Path(arg).name == NESTED_DRIVER for arg in argv)),
                f"{label}: undeclared nested build")
    return False


def validate_nested_build(build, arm, label, telemetry):
    env = build.get("environment", {})
    switches = {
        "BENDER_WPO_LOOP_ARRAY": "1",
        "BENDER_WPO_LOOP_INDEX_REUSE": "1",
        MULTI_HEADER: "0" if arm == "off" else "1",
        "BENDER_WPO_LOOP_LOCAL_FRAME": "1" if arm == "local" else "0",
        "BENDER_WPO_LOOP_POLL_VIEW": "0",
        "BENDER_WPO_SITES": "1" if telemetry else "0",
    }
    require(all(env.get(key) == value for key, value in switches.items()), f"{label}: nested switches")
    argv = build.get("argv", ())
    require(len(argv) == 9 and argv[1] == "build" and Path(argv[2]).name == NESTED_DRIVER
            and argv[3:-1] == ["--production", "--no-pgo", "--no-incremental", "--no-jit", "-o"]
            and Path(argv[-1]).name == label, f"{label}: nested build command")
    executor = build.get("executor")
    require(isinstance(executor, dict), f"{label}: missing nested executor")
    kind = executor.get("kind")
    ident = executor.get("id")
    require(type(ident) is int and ident >= 0 and "kind" in executor
            and (kind is None or (isinstance(kind, str) and bool(kind)))
            and (kind == "loop-array") == (arm != "off"), f"{label}: nested executor")
    polls = build.get("loop_polls")
    require(type(polls) is int and polls == 2 * int(arm != "off"), f"{label}: nested loop polls")
    pcs = build.get("backedge_pcs")
    require(isinstance(pcs, list) and len(pcs) == 2 and all(type(pc) is int and pc >= 0 for pc in pcs)
            and pcs[0] != pcs[1], f"{label}: invalid nested backedge PCs")


def validate_partial_groups(report, arms):
    groups = report.get("partial_groups")
    require(isinstance(groups, dict) and groups.keys() == PARTIAL_LENGTHS, "missing nested partial-group lengths")
    keys = {"vm", *arms}
    for length, outputs in groups.items():
        require(isinstance(outputs, dict) and outputs.keys() == keys
                and valid_bits(outputs["vm"]) and all(outputs[arm] == outputs["vm"] for arm in arms),
                f"length {length}: nested partial-group output parity")


def validate_nested_probe(name, workload, probe, builds, aot_arms, forced):
    for arm in (*aot_arms, *forced):
        evidence = probe[arm]
        profile = f"probe-{name}-{arm.replace('_', '-')}.json"
        require(evidence.get("profile") == profile and evidence.get("sites") == profile + ".sites.json",
                f"{name}/{arm}: nested probe receipt")
        counts = (evidence.get(key) for key in ("native_ops", "allocations", "requested_bytes"))
        require(all(type(count) is int and count >= 0 for count in counts), f"{name}/{arm}: nested probe counts")

    for arm in aot_arms:
        evidence = probe[arm]
        kernel = evidence.get("kernel")
        require(isinstance(kernel, dict) and kernel.get("name") == KERNEL
                and type(kernel.get("id")) is int and kernel["id"] == builds[f"probe-{arm}"]["executor"]["id"],
                f"{name}/{arm}: nested probe executor")
        entries, ops, exits = (kernel.get(field) for field in ("entries", "ops", "vm_exits"))
        require(type(entries) is int and entries == workload["probe_calls"]
                and type(ops) is int and workload["n"] * entries < ops <= evidence["native_ops"]
                and type(exits) is int and 0 <= exits <= entries, f"{name}/{arm}: nested probe work")


def samples(report):
    revision = report["revision"]
    require(re.fullmatch("[0-9a-f]{40}", revision) and report["reuse_indices"]
            and report["indices"] == "alternating" and not report["verify_only"], "wrong experiment")
    base, candidate = ("reuse", "local") if report.get("local_frame") else ("on", "reuse")
    nested = nested_experiment(report)
    if report.get("poll_view"):
        require(report["local_frame"], "poll view comparison requires local slots")
        base, candidate = "local", "view"
    arms = ("off", base, candidate, "c")
    builds = report["builds"]
    for arm in arms[:3]:
        guards, reused = {"off": (0, 0), "on": (11, 0), "reuse": (2, 9), "local": (2, 9), "view": (2, 9)}[arm]
        for prefix in ("", "probe-"):
            label = prefix + arm
            build = builds[label]
            if nested:
                validate_nested_build(build, arm, label, telemetry=bool(prefix))
                require(set(build["backedge_pcs"]) == set(builds["off"]["backedge_pcs"]),
                        f"{label}: nested backedge PCs differ from off")
                require(type(build.get("local_frames")) is int and type(build.get("poll_views")) is int,
                        f"{label}: missing nested frame or poll view counts")
            require(build.get("local_frames", 0) == int(arm in ("local", "view")), f"{label}: local slots")
            require(build.get("poll_views", 0) == int(arm == "view"), f"{label}: poll selection")
            if report.get("poll_view"):
                env = build["environment"]
                require(env["BENDER_WPO_LOOP_POLL_VIEW"] == str(int(arm == "view"))
                        and all(env["BENDER_WPO_LOOP_" + key] == str(int(arm != "off"))
                                for key in ("ARRAY", "INDEX_REUSE", "LOCAL_FRAME")),
                        f"{label}: switches")
            if nested:
                require(all(type(build.get(key)) is int for key in ("index_guards", "reused_guards")),
                        f"{label}: missing nested index guard counts")
            require((build["index_guards"], build["reused_guards"]) == (guards, reused),
                    f"{label}: unexpected guards")
        if nested:
            require(builds[arm]["executor"] == builds[f"probe-{arm}"]["executor"],
                    f"{arm}: timed and probe executors differ")
    if nested:
        validate_partial_groups(report, arms)
    orders = list(itertools.product(itertools.permutations(WORKLOADS), itertools.permutations(arms)))
    require(len(report["blocks"]) == len(orders), "missing launch orders")
    for name, workload in WORKLOADS.items():
        require(all(report["workloads"][name][k] == v for k, v in workload.items()), name)
        probe = report["probes"][name]
        forced = ("forced", candidate + "_forced")
        expected = report["checksums"][name]["vm"]
        if nested:
            require(valid_bits(expected) and valid_bits(probe.get("vm_bits")), f"{name}: invalid checksum bits")
            require(report["workloads"][name].get("iterations") == workload["n"] * workload["calls"],
                    f"{name}: nested workload iterations")
            validate_nested_probe(name, workload, probe, builds, arms[:3], forced)
        require(probe["vm_bits"] == probe["c_bits"]
                and all(probe[k]["bits"] == probe["vm_bits"] for k in (*arms[:3], *forced)),
                f"{name}: probe output")
        require(all(report["checksums"][name][k] == expected for k in (*arms, "off-forced",
                    base + "-forced", candidate + "-forced")), f"{name}: output parity")
        kernel = probe[base]["kernel"]
        require(kernel == probe[candidate]["kernel"] and not kernel["vm_exits"]
                and kernel["entries"] == workload["probe_calls"]
                and kernel["ops"] > workload["probe_calls"] * workload["n"], f"{name}: execution")
        require(probe["off"]["allocations"] - probe[candidate]["allocations"]
                == probe["allocations_saved"] == 2 * workload["probe_calls"]
                and probe[base]["allocations"] == probe[candidate]["allocations"]
                and all(probe[k]["kernel"] is None and probe[k]["allocations"] == probe["off"]["allocations"]
                        for k in forced), f"{name}: allocation or fallback")
        times = {arm: [] for arm in arms}
        for i, (block, (workloads, order)) in enumerate(zip(report["blocks"], orders), 1):
            row = block["samples"][name]
            require(tuple(block["workload_order"]) == workloads and tuple(block["order"]) == order
                    and tuple(row) == order, f"{name}: block {i} order")
            if nested:
                require(tuple(block["samples"]) == workloads, f"block {i}: nested workload order")
            for position, arm in enumerate(order, 1):
                ms = row[arm]["ms"]
                require(row[arm]["bits"] == expected and (not nested or type(ms) in (int, float))
                        and 0 < ms < float("inf"), f"{name}: block {i} {arm} output or elapsed time")
                times[arm].append(ms)
                yield (revision, "nested-" + name if nested else name, workload["n"], workload["calls"],
                       i, workloads.index(name) + 1, position, arm, f"{ms:.6f}", expected)
        require({arm: statistics.median(t) for arm, t in times.items()} == report["median_ms"][name],
                f"{name}: median mismatch")
        print(name, report["median_ms"][name], candidate, "wins",
              {arm: sum(a < b for a, b in zip(times[candidate], times[arm])) for arm in ("off", base)})


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("report", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    rows = list(samples(json.loads(args.report.read_text())))
    with args.output.open("x", newline="") as dest:
        writer = csv.writer(dest, lineterminator="\n")
        writer.writerow(("revision", "workload", "n", "calls", "block", "workload_position",
                         "arm_position", "arm", "elapsed_ms", "checksum_bits"))
        writer.writerows(rows)

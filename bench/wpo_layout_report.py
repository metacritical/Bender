"""AI-authored offline validation for the four-arm loop-array experiment."""
import argparse
import csv
import itertools
import json
from pathlib import Path
import re
import statistics

from wpo_layout import WORKLOADS, require


def samples(report):
    revision = report["revision"]
    require(re.fullmatch("[0-9a-f]{40}", revision) and report["reuse_indices"]
            and report["indices"] == "alternating" and not report["verify_only"], "wrong experiment")
    base, candidate = ("reuse", "local") if report.get("local_frame") else ("on", "reuse")
    nested = report.get("multi_header", False)
    if nested:
        require(nested is True and report["local_frame"] and not report["poll_view"]
                and "layout-nested.ben" in report["source_sha256"]
                and "-DLAYOUT_NESTED" in report["builds"]["c"]["argv"], "wrong nested experiment")
    if report.get("poll_view"):
        require(report["local_frame"], "poll view comparison requires local slots")
        base, candidate = "local", "view"
    arms = ("off", base, candidate, "c")
    for arm in arms[:3]:
        guards, reused = {"off": (0, 0), "on": (11, 0), "reuse": (2, 9), "local": (2, 9), "view": (2, 9)}[arm]
        for prefix in ("", "probe-"):
            build = report["builds"][prefix + arm]
            env = build["environment"]
            require(env.get("BENDER_WPO_LOOP_MULTI_HEADER", "0") == str(int(nested and arm != "off")),
                    f"{prefix}{arm}: multi-header switch")
            if nested:
                require(env["BENDER_WPO_LOOP_ARRAY"] == env["BENDER_WPO_LOOP_INDEX_REUSE"] == "1"
                        and env["BENDER_WPO_LOOP_LOCAL_FRAME"] == str(int(arm == "local"))
                        and env["BENDER_WPO_LOOP_POLL_VIEW"] == "0"
                        and env["BENDER_WPO_SITES"] == str(int(bool(prefix)))
                        and (build["executor"]["kind"] == "loop-array") == (arm != "off")
                        and build["loop_polls"] == 2 * int(arm != "off"), f"{prefix}{arm}: nested selection")
            require(build.get("local_frames", 0) == int(arm in ("local", "view")), f"{prefix}{arm}: local slots")
            require(build.get("poll_views", 0) == int(arm == "view"), f"{prefix}{arm}: poll selection")
            if report.get("poll_view"):
                require(env["BENDER_WPO_LOOP_POLL_VIEW"] == str(int(arm == "view"))
                        and all(env["BENDER_WPO_LOOP_" + key] == str(int(arm != "off"))
                                for key in ("ARRAY", "INDEX_REUSE", "LOCAL_FRAME")),
                        f"{prefix}{arm}: switches")
            require((build["index_guards"], build["reused_guards"]) == (guards, reused),
                    f"{prefix}{arm}: unexpected guards")
    orders = list(itertools.product(itertools.permutations(WORKLOADS), itertools.permutations(arms)))
    require(len(report["blocks"]) == len(orders), "missing launch orders")
    for name, workload in WORKLOADS.items():
        require(all(report["workloads"][name][k] == v for k, v in workload.items()), name)
        probe = report["probes"][name]
        forced = ("forced", candidate + "_forced")
        require(probe["vm_bits"] == probe["c_bits"]
                and all(probe[k]["bits"] == probe["vm_bits"] for k in (*arms[:3], *forced)),
                f"{name}: probe output")
        expected = report["checksums"][name]["vm"]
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
            for position, arm in enumerate(order, 1):
                ms = row[arm]["ms"]
                require(row[arm]["bits"] == expected and 0 < ms < float("inf"), (name, i, arm))
                times[arm].append(ms)
                yield (revision, "nested-" + name if nested else name, workload["n"], workload["calls"], i, workloads.index(name) + 1,
                       position, arm, f"{ms:.6f}", expected)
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

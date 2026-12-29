"""AI-authored offline validation and CSV export for wpo_jit_modes.py."""
import argparse
import csv
import json
from pathlib import Path
import re
import statistics


MODES = ("vm", "vm+jit", "vm+jit+pgo", "native+wpo", "native+wpo+pgo", "native+wpo+pgo+jit")
PAIRS = (("vm+jit", "vm"), ("vm+jit+pgo", "vm+jit"), ("native+wpo", "vm+jit"),
         ("native+wpo+pgo", "native+wpo"), ("native+wpo+pgo+jit", "native+wpo+pgo"))
HEADER = ("revision", "case", "layout", "args", "block", "position", "mode", "elapsed_ms",
          "unscored_reason", "native_observations", "native_probe_entries", "jit_probe_entries",
          "jit_probe_compiled", "jit_probe_compile_ns", "jit_warmup_matches",
          "jit_seeded_entries", "native_probe_ops", "native_pgo_branch_hits", "joint_probe_jit_entries",
           "native_probe_retired")
COPY_HEADER = ("array_copy_enabled", "copy_probe_entries", "copy_probe_iterations")
LINKED_COPY_HEADER = ("linked_copy_enabled", "linked_copy_sites",
                      "linked_copy_probe_entries", "linked_copy_probe_iterations",
                      "joint_copy_probe_entries", "joint_copy_probe_iterations",
                      "joint_linked_copy_probe_entries", "joint_linked_copy_probe_iterations")


def copy_counts(probe, enabled):
    packets = [line for line in probe["regions"] if line.startswith("direct-copy:")]
    if not packets and not enabled:
        return 0, 0
    match = re.fullmatch(r"direct-copy: entries=(\d+) iterations=(\d+)", packets[0]) if len(packets) == 1 else None
    if not match:
        raise ValueError("missing or malformed array copy report")
    entries, iterations = map(int, match.groups())
    # Only completed stores count. The current counted ABI limits a
    # single entry to 128 iterations, including a partial interrupted batch.
    if not enabled or entries > probe["entries"] or not entries <= iterations <= 128 * entries:
        raise ValueError("impossible array copy counts")
    return entries, iterations


def linked_copy_counts(probe, totals, sites):
    packets = [line for line in probe["regions"] if line.startswith("direct-linked-copy:")]
    if not packets:
        return 0, 0
    match = (re.fullmatch(r"direct-linked-copy: entries=(\d+) iterations=(\d+)", packets[0])
             if len(packets) == 1 else None)
    if not match:
        raise ValueError("malformed linked copy report")
    entries, iterations = map(int, match.groups())
    ordinary_entries = totals[0] - entries
    ordinary_iterations = totals[1] - iterations
    if ((entries and not sites) or entries > totals[0] or iterations > totals[1]
            or not ordinary_entries <= ordinary_iterations <= 128 * ordinary_entries
            or not entries <= iterations <= 128 * entries):
        raise ValueError("impossible linked copy counts")
    return entries, iterations


def validate_jit(probe, context, records=None):
    fields = ["entries", "compiled"]
    if records is not None:
        fields += ["records", "matches", "seeded"]
    if (any(type(probe[k]) is not int or probe[k] < 0 for k in fields)
            or (probe["entries"] and not probe["compiled"])):
        raise ValueError(f"{context}: impossible JIT counters")
    if records is not None and (probe["records"] != records
            or (probe["matches"] and not records) or probe["seeded"] > probe["entries"]
            or (probe["seeded"] and not probe["matches"])):
        raise ValueError(f"{context}: inconsistent warmup feedback")


def rows(report):
    rev = report["revision"]
    if (not report.get("verified") or not report["cases"]
            or not rev.startswith(report["compiler"].rsplit("-", 1)[-1])
            or not re.fullmatch("[a-f0-9]{40}", rev)):
        raise ValueError("incomplete run or inconsistent revision")
    first = next(iter(report["cases"].values()))
    for workload, case in report["cases"].items():
        has_copy = "array_copy" in case
        if has_copy and type(case["array_copy"]) is not bool:
            raise ValueError("invalid array copy switch")
        if case.get("array_copy") != first.get("array_copy"):
            raise ValueError("mixed array copy policies or report formats")
        has_linked_copy = "linked_copy" in case
        linked_copy = case.get("linked_copy")
        if has_linked_copy and (not has_copy or type(linked_copy) is not bool
                                or (linked_copy and not case["array_copy"])):
            raise ValueError("invalid linked copy switch")
        if linked_copy != first.get("linked_copy"):
            raise ValueError("mixed linked copy policies or report formats")
        builds = case["builds"]
        for label, build in builds.items():
            if has_linked_copy != ("linked_copy_sites" in build):
                raise ValueError(f"{workload}/{label}: incomplete linked copy metadata")
            sites = build.get("linked_copy_sites", 0)
            if type(sites) is not int or sites < 0 or (sites and (not linked_copy or label == "vm")):
                raise ValueError(f"{workload}/{label}: invalid linked copy site count")
        if (builds["cold"]["accepted"] or builds["static"]["accepted"] or builds["static"]["branch_sites"]
                or builds["static"]["flags"] != ["--production", "--no-pgo"]
                or builds["cold"]["flags"] != builds["trained"]["flags"]
                or builds["trained"]["flags"] != ["--production"]):
            raise ValueError(f"{workload}: unexpected profile on cold build")
        if set(case["panels"]) != ({"array", "f32", "f64"} if workload == "update" else {workload}):
            raise ValueError(f"{workload}: missing panel")
        for layout, data in case["panels"].items():
            blocks = data["blocks_ms"]
            if not blocks or len(blocks) % 6:
                raise ValueError(f"{layout}: incomplete launch orders")
            for i, block in enumerate(blocks):
                if list(block) != [MODES[(i + x) % 6] for x in (0, 1, 5, 2, 4, 3)]:
                    raise ValueError(f"{layout}: order mismatch in block {i + 1}")
            qualified = set()
            for mode in MODES:
                times = [b[mode] for b in blocks]
                if (not all(0 < t < float("inf") for t in times)
                        or statistics.median(times) != data["diagnostic_ms"][mode]):
                    raise ValueError(f"{layout}/{mode}: timing mismatch")
                label = "vm" if mode.startswith("vm") else "static" if mode == "native+wpo" else "trained"
                evidence = builds[label]["accepted"]
                combined = mode == "native+wpo+pgo+jit"
                work = {} if label == "vm" else data["work"]["joint" if combined else label]
                joint = data["probes"]["joint"] if combined else {}
                jit = data["probes"][mode] if "+jit" in mode else {}
                if not has_linked_copy and any(line.startswith("direct-linked-copy:")
                                               for p in (jit, joint) for line in p.get("regions", [])):
                    raise ValueError("linked copy report without metadata")
                counts, joint_copies = ("", ""), ("", "")
                if "+jit" in mode:
                    validate_jit(jit, f"{layout}/{mode}", builds[label]["records"] if "+pgo" in mode else None)
                if combined:
                    validate_jit(joint, f"{layout}/joint", case["joint_training"]["records"])
                    if has_copy:
                        joint_copies = copy_counts(joint, case["array_copy"])
                extra = ()
                if has_copy:
                    if jit:
                        counts = copy_counts(jit, case["array_copy"])
                    extra = (int(case["array_copy"]), *counts)
                sites = builds[label].get("linked_copy_sites", 0)
                linked_copies, joint_linked_copies = ("", ""), ("", "")
                if has_linked_copy:
                    if jit:
                        linked_copies = linked_copy_counts(jit, counts, sites)
                    if joint:
                        joint_linked_copies = linked_copy_counts(joint, joint_copies, sites)
                    extra += (int(linked_copy), sites, *linked_copies, *joint_copies, *joint_linked_copies)
                if work:
                    if any(type(work[k]) is not int or work[k] < 0 for k in (
                            "native_entries", "native_ops", "retired", "branch_hits")):
                        raise ValueError(f"{layout}/{mode}: invalid native counters")
                    if work["branch_hits"] and not builds[label]["branch_sites"]:
                        raise ValueError(f"{layout}/{mode}: branch work without emitted hints")
                if combined and (case["joint_training"]["records"] != joint["records"]
                                 or joint["records"] != jit["records"]):
                    raise ValueError(f"{layout}/{mode}: inconsistent joint training")
                scored = ((label == "vm" or all(work[k] > 0 for k in ("native_entries", "native_ops", "retired")))
                           and (label != "trained" or (evidence > 0 and work["branch_hits"] > 0))
                           and (not combined or joint["entries"] > 0)
                           and (not combined or not sites
                                or (linked_copies[0] > 0 and joint_linked_copies[0] > 0))
                           and ("+jit" not in mode or (jit["entries"] > 0 and jit["compiled"] > 0))
                          and (mode != "vm+jit+pgo" or jit["seeded"] > 0))
                reason = data["unscored"].get(mode, "")
                if (bool(reason) == scored or (mode in data["median_ms"]) != scored
                        or (scored and data["median_ms"][mode] != statistics.median(times))):
                    raise ValueError(f"{layout}/{mode}: inconsistent scoring")
                if scored:
                    qualified.add(mode)
                for i, ms in enumerate(times):
                    yield (rev, workload, layout if workload == "update" else "",
                           " ".join(data["args"]) or "stdin:" + str(max(map(int, case["stdin"]))),
                           i + 1, list(blocks[i]).index(mode) + 1, mode, f"{ms:.6f}", reason,
                           evidence if label == "trained" else "", work.get("native_entries", ""),
                           jit.get("entries", ""), jit.get("compiled", ""), jit.get("compile-ns", ""),
                            jit.get("matches", ""), jit.get("seeded", ""), work.get("native_ops", ""),
                            work.get("branch_hits", ""), joint.get("entries", ""), work.get("retired", ""), *extra)
            if set(data["median_ms"]) != qualified or set(data["unscored"]) != set(MODES) - qualified:
                raise ValueError(f"{layout}: unexpected scoring labels")
            expected = {f"{a} vs {b}": sum(row[a] < row[b] for row in blocks)
                        for a, b in PAIRS if a in qualified and b in qualified}
            if data["wins"] != expected:
                raise ValueError(f"{layout}: inconsistent paired wins")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("report", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    samples = list(rows(json.loads(args.report.read_text())))
    with args.output.open("x", newline="") as dest:
        writer = csv.writer(dest, lineterminator="\n")
        writer.writerow((HEADER + COPY_HEADER + LINKED_COPY_HEADER)[:len(samples[0])])
        writer.writerows(samples)
    print(f"Verified {len(samples)} launches, {sum(bool(r[8]) for r in samples)} diagnostic only")


if __name__ == "__main__":
    main()

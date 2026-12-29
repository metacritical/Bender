"""AI-authored export of a completed clean Spec run, with milliseconds and launch orders."""
import argparse
import csv
import json
from pathlib import Path
import statistics


def export(directory, destination, storage=False, results=False, indices=False, variants=False,
           reuse=False, induction=False, nested=False, forward=False, shadow=False, names=False):
    def read(path):
        return json.loads((directory / path).read_text())

    build = read("forward.json" if forward else "build.json")
    revision = build["revision"]
    if not revision.startswith(build["compiler"].split("-")[-1]):
        raise ValueError("inconsistent compiler identity")
    rows = []

    def panel(label, n, blocks, medians, count):
        if len(blocks) != count or any(set(b) != set(medians) for b in blocks):
            raise ValueError(f"incomplete panel: {label}")
        for arm, median in medians.items():
            if statistics.median(b[arm] for b in blocks) != median:
                raise ValueError(f"median mismatch: {label}/{arm}")
        for block, samples in enumerate(blocks, start=1):
            for position, (arm, ms) in enumerate(samples.items(), start=1):
                if not 0 < ms < float("inf"):
                    raise ValueError("invalid timing")
                rows.append([revision, label, n, block, position, arm, f"{ms:.6f}"])
        print(label, {arm: round(ms, 3) for arm, ms in medians.items()})

    if forward:
        forward_panel(build, panel)
    elif names:
        name_panels(build, read("names.json"), panel)
    elif results or variants:
        result_panels(build, read("results.json"), None if variants else read("forward.json"), panel)
    elif storage or indices or reuse or induction or nested or shadow:
        extra = ("NESTED_SHADOW" if shadow else "VECTOR_INDEX" if indices else "VECTOR_REUSE" if reuse else
                 "NESTED_INDUCTION" if nested else "INDUCTION" if induction else None)
        storage_panels(build, read("storage/results.json"), panel, extra)
    else:
        layout_panels(build, read("layout/results.json"), read("guard.json"), read("signed.json"), panel)
    with destination.open("x", newline="") as f:
        writer = csv.writer(f, lineterminator="\n")
        writer.writerow(["revision", "experiment", "n", "block", "position", "arm", "elapsed_ms"])
        writer.writerows(rows)


def paired(label, n, data, count, panel):
    blocks = data["blocks_ms"]
    if set(data["median_ms"]) != {"on", "off"}:
        raise ValueError(f"missing timing arm: {label}")
    for i, block in enumerate(blocks):
        if list(block) != (["on", "off"] if i % 2 else ["off", "on"]):
            raise ValueError(f"unexpected launch order: {label}/{i}")
    if sum(b["on"] < b["off"] for b in blocks) != data["wins"]:
        raise ValueError(f"win count mismatch: {label}")
    panel(label, n, blocks, data["median_ms"], count)


def forward_panel(forward, panel):
    if forward["native_sha256"]["off"] == forward["native_sha256"]["on"]:
        raise ValueError("expected distinct forwarding builds")
    if forward["hits"] <= 0 or forward["misses"] < 0 or forward["hits"] + forward["misses"] != 400_000:
        raise ValueError("incomplete forwarding counts")
    paired("lexical-forward", 400_000, forward, 10, panel)


def name_panels(build, run, panel):
    native = run["native"]
    panels = run["panels"]
    if (run["revision"] != build["revision"] or run["compiler"] != build["compiler"]
            or run["sha256"] != build["sha256"]["bender"] or run["iterations"] != 2_000_000
            or native["enabled"] != run["probe"] or native["enabled"] == native["disabled"]
            or native["absent"] != native["disabled"] or run["binaries"]["on"] == run["binaries"]["off"]
            or set(panels) != {"valid", "range", "receiver", "result-f64", "result-array"}):
        raise ValueError("inconsistent named Spec experiment")
    for name, data in panels.items():
        c = data["counts"]
        strip = panels["result-f64" if name.startswith("result-") else "valid"]["strip"]
        mismatch = name in ("receiver", "result-array")
        if (any(type(v) is not int or v < 0 for v in c.values()) or data["strip"] != strip
                or (mismatch and (not c["refused"] or c["exits"]))
                or (not mismatch and not c["exits"])
                or (name == "valid" and (not c["active"] or c["range-refused"] or c["generic-active"]))
                or (name == "range" and (c["active"] or not c["range-refused"] or not c["generic-active"]))):
            raise ValueError(f"inconsistent named Spec execution: {name}")
        paired("spec-names-" + name, run["iterations"], data, 8, panel)


def result_panels(build, returns, forward, panel):
    variants = forward is None
    if variants != returns.get("variants", False):
        raise ValueError("wrong result experiment")
    for report in ([returns] if variants else [returns, forward]):
        if report["revision"] != build["revision"] or report["compiler"] != build["compiler"]:
            raise ValueError("mixed revisions in result run")
    if returns["sha256"] != build["sha256"]["bender"]:
        raise ValueError("result run used a different compiler")
    if (returns["iterations"] != 2_000_000 or returns["check_size"] != 200_000
            or returns["builds"]["off"]["native"] == returns["builds"]["on"]["native"]):
        raise ValueError("expected distinct native builds and the checked workload sizes")

    for layout in ("f64", "f32", "array"):
        counters = returns["probes"][layout]
        if variants or layout == "f64":
            valid = counters["exits"] > 0
        else:
            valid = counters["exits"] == 0 and counters["refused"] > 0
        if not valid:
            raise ValueError(f"missing execution or refusal evidence: {layout}")
        prefix = "vector-variants-" if variants else "spec-result-"
        paired(prefix + layout, returns["iterations"], returns["panels"][layout], 8, panel)
    if variants:
        names = returns["probes"]
        root = names["f64"]["strip"]
        if names["f32"]["strip"] != root + "_alternate" or names["array"]["strip"] != root + "_ordinary":
            raise ValueError("layout execution counters do not identify the same header")
        return
    forward_panel(forward, panel)


def storage_panels(build, report, panel, extra=None):
    if (report["revision"] != build["revision"] or report["compiler"] != build["compiler"]
            or report["sha256"] != build["sha256"]["bender"]):
        raise ValueError("storage run used a different compiler")
    experiments = (("fannkuch", "S32_FLOW"), ("nbody", "F64_FLOW"), ("k-nucleotide", "TABLE_REUSE"))
    if extra:
        experiments = (("fannkuch" if extra in ("INDUCTION", "NESTED_INDUCTION", "NESTED_SHADOW") else "nbody", extra),)
    for name, switch in experiments:
        data = report["workloads"][name]
        first = "native" if name == "k-nucleotide" else "ordinary"
        arms = [first, "off", "on", "c"]
        builds = data["builds"]
        key = "BENDER_WPO_" + switch
        shared = {"BENDER_WPO_" + ("S32_FLOW" if name == "fannkuch" else "F64_FLOW"): "1"} if extra else {}
        if extra == "NESTED_INDUCTION":
            shared["BENDER_WPO_INDUCTION"] = "1"
            if data["probe"] != "nested induction indices":
                raise ValueError("missing inner-loop evidence")
        if extra == "NESTED_SHADOW":
            shared.update(BENDER_WPO_INDUCTION="1", BENDER_WPO_NESTED_INDUCTION="1")
            if (data["probe"] != "nested shadow entries" or builds["on-probe"]["accesses"] <= 0
                    or builds["off"]["nested_sites"] <= 0
                    or builds["on"]["nested_sites"] != builds["off"]["nested_sites"]
                    or builds["on"]["native"] == builds["off"]["native"]):
                raise ValueError("missing shadow execution or unmatched inner-loop lowering")
        if (set(data["median_ms"]) != set(arms) or data["events"] <= 0
                or builds["on-probe"]["native"] != builds["on"]["native"]
                or builds["on"]["source"] != builds["off"]["source"]
                or builds["off"]["settings"] != {key: "0", **shared}
                or builds["on"]["settings"] != {key: "1", **shared}
                or builds["on"]["sites"] <= 0 or builds["off"]["sites"] or builds[first]["sites"]):
            raise ValueError(f"unmatched builds or missing execution evidence: {name}")
        blocks = data["blocks_ms"]
        for i, block in enumerate(blocks):
            order = [arms[(i // 2 + j) % 4] for j in (0, 1, 3, 2)]
            if list(block) != (order[::-1] if i % 2 else order):
                raise ValueError(f"unexpected launch order: {name}/{i}")
        if sum(b["on"] < b["off"] for b in blocks) != data["wins"]:
            raise ValueError(f"paired win count mismatch: {name}")
        label = extra.lower().replace("_", "-") + "-" + name if extra else name
        panel(label, data["large"], blocks, data["median_ms"], 8)


def layout_panels(build, layout, guard, signed, panel):
    if (not all(r["revision"] == build["revision"] for r in (layout, guard, signed))
            or layout["bender"]["version"] != build["compiler"]
            or layout["bender"]["sha256"] != guard["compiler"]
            or guard["compiler"] != build["sha256"]["bender"]):
        raise ValueError("inconsistent compiler identity")
    panel("guarded-update", guard["iterations"], guard["blocks_ms"], guard["median_ms"], 8)
    panel("signed-fannkuch", signed["n"], signed["blocks_ms"], signed["median_ms"], 10)
    for name in ("fannkuch", "nbody"):
        data = layout["workloads"][name]
        for arm, result in data["checks"].items():
            if arm == "check_vm":
                continue
            for mode, run in result.items():
                n = data["perf_n"] if mode == "performance" else data["check_n"]
                if run["stdout_sha256"] != data["expected"][str(n)]["sha256"]:
                    raise ValueError(f"output mismatch: {name}/{arm}/{mode}")
        blocks = []
        for b in layout["blocks"]:
            samples = b["samples_ms"][name]
            if list(samples) != b["order"]:
                raise ValueError("order mismatch")
            blocks.append(samples)
        panel(name, data["perf_n"], blocks, layout["median_ms"][name], 12)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("destination", type=Path)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--storage", action="store_true")
    group.add_argument("--results", action="store_true")
    group.add_argument("--names", action="store_true")
    group.add_argument("--forward", action="store_true")
    group.add_argument("--indices", action="store_true")
    group.add_argument("--reuse", action="store_true")
    group.add_argument("--induction", action="store_true")
    group.add_argument("--nested", action="store_true")
    group.add_argument("--shadow", action="store_true")
    group.add_argument("--variants", action="store_true")
    args = parser.parse_args()
    export(**vars(args))

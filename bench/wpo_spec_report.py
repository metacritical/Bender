"""AI-authored export of a completed clean Spec run, with milliseconds and launch orders."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import re
import statistics
import sys

import wpo_array_reuse_entry as entry
import wpo_array_transfer as transfer


def unique_object(pairs):
    obj = {}
    for key, value in pairs:
        if key in obj:
            raise ValueError(f"duplicate JSON key: {key}")
        obj[key] = value
    return obj


def export(directory, destination, storage=False, results=False, indices=False, variants=False,
           reuse=False, induction=False, nested=False, forward=False, shadow=False, names=False,
           name_layouts=False, array_induction=False, array_reuse=False, array_reuse_entry=False,
           array_transfer=False):
    if array_reuse_entry and any((storage, results, indices, variants, reuse, induction, nested,
                                  forward, shadow, names, name_layouts, array_induction, array_reuse, array_transfer)):
        raise ValueError("array reuse entry qualification requires a separate mode")
    if array_transfer and any((storage, results, indices, variants, reuse, induction, nested,
                               forward, shadow, names, name_layouts, array_induction, array_reuse)):
        raise ValueError("array transfer qualification requires a separate mode")
    array_mode = ("array-transfer" if array_transfer else "array-reuse-entry" if array_reuse_entry else
                  "array-reuse" if array_reuse else "array-induction" if array_induction else None)

    def read(path):
        return json.loads((directory / path).read_text(),
                          object_pairs_hook=unique_object if names or name_layouts or array_mode else None)

    build = read("forward.json" if forward else "build.json")
    if names or name_layouts or array_mode:
        validate_spec_build(build, name_layouts, array_mode)
    elif not build["revision"].startswith(build["compiler"].split("-")[-1]):
        raise ValueError("inconsistent compiler identity")
    revision = build["revision"]
    rows = []

    def panel(label, n, blocks, medians, count):
        if len(blocks) != count or any(set(b) != set(medians) for b in blocks):
            raise ValueError(f"incomplete panel: {label}")
        for arm, median in medians.items():
            if statistics.median(b[arm] for b in blocks) != median:
                raise ValueError(f"median mismatch: {label}/{arm}")
        for block, samples in enumerate(blocks, start=1):
            for position, (arm, ms) in enumerate(samples.items(), start=1):
                if type(ms) not in (int, float) or not 0 < ms < float("inf"):
                    raise ValueError("invalid timing")
                rows.append([revision, label, n, block, position, arm, f"{ms:.6f}"])
        print(label, {arm: round(ms, 3) for arm, ms in medians.items()})

    if forward:
        forward_panel(build, panel)
    elif names or name_layouts:
        name_panels(build, read("layouts.json" if name_layouts else "names.json"), panel, name_layouts)
    elif results or variants:
        result_panels(build, read("results.json"), None if variants else read("forward.json"), panel)
    elif array_reuse_entry:
        array_reuse_entry_panel(build, read("storage/results.json"), directory / "storage/nbody", panel)
    elif array_transfer:
        array_transfer_panels(build, read("storage/results.json"), directory / "storage/fannkuch", panel)
    elif storage or indices or reuse or induction or nested or shadow or array_mode:
        extra = (array_mode.upper().replace("-", "_") if array_mode else
                 "NESTED_SHADOW" if shadow else "VECTOR_INDEX" if indices else "VECTOR_REUSE" if reuse else
                 "NESTED_INDUCTION" if nested else "INDUCTION" if induction else None)
        report = read("storage/results.json")
        storage_panels(build, report, panel, extra)
        if array_reuse:
            verify_array_reuse(directory / "storage/nbody", report["workloads"]["nbody"])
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


def exact_keys(obj, keys, label):
    if not isinstance(obj, dict) or obj.keys() != keys:
        raise ValueError(f"unexpected keys: {label}")


def require_sha256(value, label):
    if not isinstance(value, str) or not re.fullmatch(r"[0-9a-f]{64}", value):
        raise ValueError(f"invalid SHA-256: {label}")


def validate_spec_build(build, layouts=False, array_mode=None):
    exact_keys(build, {"revision", "compiler", "sha256", "commands"}, "build.json")
    revision, compiler = build["revision"], build["compiler"]
    if not isinstance(revision, str) or not re.fullmatch(r"[0-9a-f]{40}", revision):
        raise ValueError("invalid Spec revision")
    if (not isinstance(compiler, str)
            or not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+(?:-[0-9A-Za-z.-]+)?-[0-9a-f]{4,40}", compiler)
            or not revision.startswith(compiler.rsplit("-", 1)[1])):
        raise ValueError("inconsistent Spec compiler identity")
    hashes = build["sha256"]
    exact_keys(hashes, {"bender", "libbender.a", "bender.h"}, "build hashes")
    for name, digest in hashes.items():
        require_sha256(digest, name)
    commands = build["commands"]
    prefix = ["make", "NATIVE_EXECUTORS=1"]
    measure = (["test-wpo-spec-names", 'ARGS=--layouts --measure "$$SPEC_RESULTS/layouts.json"']
               if layouts else ["bench-wpo-spec-names", 'ARGS="$$SPEC_RESULTS/names.json"'])
    expected = [prefix + ["clean"], prefix + ["-j6", "all"]]
    if array_mode:
        target = "array-reuse" if array_mode == "array-reuse-entry" else array_mode
        expected.append(prefix + ["test-wpo-" + target])
        measure = ["bench-wpo-storage", 'ARGS=--out "$$SPEC_RESULTS/storage" --' + array_mode]
    if commands != [*expected, prefix + measure]:
        raise ValueError("invalid Spec build commands")


def validate_name_counts(name, counts):
    keys = {"refused", "exits", "interrupts"}
    spec_keys = ("active", "range-refused", "generic-active")
    has_spec = not name.startswith("result-")
    if has_spec:
        keys.update(spec_keys)
    exact_keys(counts, keys, f"{name} counters")
    if any(type(value) is not int or not 0 <= value < 2**64 for value in counts.values()):
        raise ValueError(f"invalid named Spec counter: {name}")

    refused, exits, interrupts = (counts[key] for key in ("refused", "exits", "interrupts"))
    spec_counts = tuple(counts[key] for key in spec_keys) if has_spec else ()
    completed = exits + interrupts
    if name in ("receiver", "result-array"):
        # Both typed receiver checks refuse before reaching a loop or a Spec range check.
        if not refused or completed or any(spec_counts):
            raise ValueError(f"inconsistent named Spec receiver guard: {name}")
        return
    if not exits:
        raise ValueError(f"missing named Spec strip exit: {name}")
    if not has_spec:
        return

    active, range_refused, generic = spec_counts
    # Activation is counted once per call. Calls can refuse before activation or
    # after it, but exits and interrupts require activation. Range refusal
    # dispatches to the generic twin, whose outcome is counted by the same probe.
    total = completed + refused
    if name == "valid":
        consistent = not range_refused and not generic and completed <= active <= total
    else:
        consistent = not active and completed <= generic <= range_refused <= total
    if not consistent:
        raise ValueError(f"inconsistent named Spec activation: {name}")


def validate_dispatch(name, strip, dispatch):
    chosen = "_ordinary" if name in ("receiver", "result-array") else ""
    suffixes = ("", "_alternate", "_ordinary")
    exact_keys(dispatch, {strip + suffix for suffix in suffixes}, f"{name} layout probes")
    for suffix in suffixes:
        counts = dispatch[strip + suffix]
        if counts != [0, int(suffix == chosen), 0] or any(type(v) is not int for v in counts):
            raise ValueError(f"unexpected layout execution: {name}/{suffix}")


def name_panels(build, run, panel, layouts=False):
    keys = {"revision", "compiler", "sha256", "fixture", "iterations", "binaries", "native", "probe", "panels"}
    if layouts:
        keys.update(("multiple", "multiple_probe"))
    exact_keys(run, keys, "named Spec report")
    require_sha256(run["sha256"], "names compiler")
    require_sha256(run["fixture"], "names fixture")
    require_sha256(run["probe"], "names probe")
    native = run["native"]
    binaries = run["binaries"]
    exact_keys(native, {"absent", "disabled", "enabled", "spec-off", "wpo-off"}, "native builds")
    exact_keys(binaries, {"on", "off"}, "timed binaries")
    for hashes in (native, binaries):
        for name, digest in hashes.items():
            require_sha256(digest, name)
    if (run["revision"] != build["revision"] or run["compiler"] != build["compiler"]
            or run["sha256"] != build["sha256"]["bender"]):
        raise ValueError("inconsistent named Spec compiler")
    if type(run["iterations"]) is not int or run["iterations"] != 2_000_000:
        raise ValueError("invalid named Spec workload size")
    # The literal control has no Spec-dependent lowering in this fixture.
    if (native["absent"] != native["disabled"] or native["disabled"] != native["spec-off"]
            or len({native["disabled"], native["enabled"], native["wpo-off"]}) != 3
            or native["enabled"] != run["probe"] or binaries["on"] == binaries["off"]):
        raise ValueError("inconsistent named Spec flag controls")
    if layouts:
        require_sha256(run["multiple"], "multiple layouts")
        if run["multiple"] != run["multiple_probe"] or run["multiple"] in native.values():
            raise ValueError("inconsistent named Spec layout builds")

    panels = run["panels"]
    exact_keys(panels, {"valid", "range", "receiver", "result-f64", "result-array"}, "named Spec panels")
    strips = {}
    for name, data in panels.items():
        keys = {"strip", "counts", "blocks_ms", "median_ms", "wins"}
        if layouts:
            keys.add("dispatch")
        exact_keys(data, keys, name)
        strip = data["strip"]
        if not isinstance(strip, str) or not re.fullmatch(r"nxls_nx_(?:0|[1-9][0-9]*)_(?:0|[1-9][0-9]*)", strip):
            raise ValueError(f"invalid named Spec strip: {name}")
        root = "result-f64" if name.startswith("result-") else "valid"
        if strips.setdefault(root, strip) != strip:
            raise ValueError(f"mismatched named Spec strip: {name}")
        validate_name_counts(name, data["counts"])
        if layouts:
            validate_dispatch(name, strip, data["dispatch"])

        blocks = data["blocks_ms"]
        if not isinstance(blocks, list) or len(blocks) != 8:
            raise ValueError(f"invalid named Spec timing blocks: {name}")
        if type(data["wins"]) is not int or not 0 <= data["wins"] <= len(blocks):
            raise ValueError(f"invalid named Spec win count: {name}")
        for timings in [data["median_ms"], *blocks]:
            exact_keys(timings, {"on", "off"}, f"{name} timings")
            if any(type(ms) not in (int, float) or not 0 < ms <= sys.float_info.max
                   for ms in timings.values()):
                raise ValueError(f"invalid named Spec timing: {name}")
    bump_executor = strips["valid"].rsplit("_", 1)[0]
    result_executor = strips["result-f64"].rsplit("_", 1)[0]
    if bump_executor == result_executor:
        raise ValueError("expected distinct named Spec executors")
    prefix = "spec-name-layouts-" if layouts else "spec-names-"
    for name, data in panels.items():
        paired(prefix + name, run["iterations"], data, 8, panel)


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


def verify_array_reuse(work, data):
    def checked(path, expected):
        raw = path.read_bytes()
        if path.is_symlink() or hashlib.sha256(raw).hexdigest() != expected:
            raise ValueError(f"changed array reuse artifact: {path}")
        return raw

    for arm, info in data["builds"].items():
        checked(work / arm, info["binary"])
        if arm != "c":
            code = checked(work / (arm + "-native/native.c"), info["native"])
            if code.count(b"/* array read reuse */") != info["sites"]:
                raise ValueError("array reuse sites differ from generated code")
    exact_keys(data["probe_logs"], {str(data["small"]), str(data["large"])}, "probe logs")
    for n, count in ((data["small"], data["events"]), (data["large"], data["large_events"])):
        log = checked(work / f"reuse-{n}.log", data["probe_logs"][str(n)])
        rows = re.findall(rb"^array-reuse: reused=(\d+)$", log, re.M)
        if (type(count) is not int or count <= 0 or count != sum(map(int, rows))
                or len(rows) != log.count(b"array-reuse:")):
            raise ValueError(f"unverified reuse at N={n}")


def check_storage_compiler(build, report):
    if (report["revision"] != build["revision"] or report["compiler"] != build["compiler"]
            or report["sha256"] != build["sha256"]["bender"]):
        raise ValueError("storage run used a different compiler")


def array_reuse_entry_panel(build, report, work, panel):
    exact_keys(report, {"revision", "platform", "compiler", "sha256", "cc", "workloads"}, "storage report")
    check_storage_compiler(build, report)
    exact_keys(report["workloads"], {"nbody"}, "array reuse entry workloads")
    data = report["workloads"]["nbody"]
    exact_keys(data, {"small", "large", "builds", "checks", "probe", "events", "blocks_ms",
                      "median_ms", "wins", "outputs", "probe_logs"}, "array reuse entry report")
    entry.verify_artifacts(work, data)
    blocks = data["blocks_ms"]
    if not isinstance(blocks, list) or len(blocks) != 8 or type(data["wins"]) is not int:
        raise ValueError("invalid array reuse entry timings")
    for timings in [data["median_ms"], *blocks]:
        exact_keys(timings, set(entry.ARMS), "array reuse entry timing arms")
        if any(type(ms) not in (int, float) or not 0 < ms <= sys.float_info.max for ms in timings.values()):
            raise ValueError("invalid array reuse entry timing")
    storage_panel(data, entry.ARMS, "array-reuse-entry-nbody", panel)
    print("array-reuse-entry-nbody completed reuses", data["events"])


def array_transfer_panels(build, report, work, panel):
    exact_keys(report, {"revision", "platform", "compiler", "sha256", "cc", "workloads",
                        "build_inputs", "bender_path", "cc_path"}, "array transfer storage report")
    check_storage_compiler(build, report)
    if (report["build_inputs"] != build["sha256"]
            or any(not isinstance(report[key], str) or not report[key].strip() for key in ("cc", "platform"))):
        raise ValueError("inconsistent array transfer build evidence")
    exact_keys(report["workloads"], {"fannkuch"}, "array transfer workloads")
    data = report["workloads"]["fannkuch"]
    transfer.verify_artifacts(work, data, report["bender_path"], report["cc_path"])
    label = "array-transfer-fannkuch"
    for n in transfer.SIZES:
        panel(label, n, transfer.panel_blocks(data["blocks"], n), data["median_ms"][str(n)], 8)
    print(label, "copied elements", [(r["arm"], r["n"], r["copied"]) for r in data["probes"]])


def storage_panels(build, report, panel, extra=None):
    check_storage_compiler(build, report)
    experiments = (("fannkuch", "S32_FLOW"), ("nbody", "F64_FLOW"), ("k-nucleotide", "TABLE_REUSE"))
    if extra:
        experiments = (("fannkuch" if extra in ("INDUCTION", "NESTED_INDUCTION", "NESTED_SHADOW", "ARRAY_INDUCTION") else "nbody", extra),)
    for name, switch in experiments:
        data = report["workloads"][name]
        array_mode = extra in ("ARRAY_INDUCTION", "ARRAY_REUSE")
        first = "native" if name == "k-nucleotide" or array_mode else "ordinary"
        arms = [first, "off", "on", "c"]
        builds = data["builds"]
        key = "BENDER_WPO_" + switch
        shared = {"BENDER_WPO_" + ("S32_FLOW" if name == "fannkuch" else "F64_FLOW"): "1"} if extra else {}
        if array_mode:
            shared = {}
            small, large, probe = ((7, 10, "array induction accesses") if extra == "ARRAY_INDUCTION"
                                   else (1000, 5000000, "ordinary array reuses"))
            exact_keys(report["workloads"], {name}, "array workloads")
            exact_keys(builds, {*arms, "on-probe"}, "array builds")
            def digest(path):
                return hashlib.sha256((Path(__file__).parent / "benchmarksgame" / path).read_bytes()).hexdigest()
            if (data["checks"] != {str(small): digest(f"expected/{name}.{small}.out"),
                                   str(large): digest(f"expected/perf/{name}.{large}.out")}
                    or builds["on"]["source"] != digest(f"{name}.ben")
                    or builds["c"]["source"] != digest(f"ports/c/{name}.c")
                    or len({builds[a]["binary"] for a in builds}) != len(builds)):
                raise ValueError("expected canonical sources, outputs and separate builds")
            require_sha256(builds["c"]["binary"], "c/binary")
            probe_settings = {"BENDER_WPO_" + flag: "1" for flag in (
                extra, "TVEC_BOUNDS", "NEST", "DIRECT", "STATE", "UNBOXED",
                "RECURSIVE", "SCALAR", "SPEC", "PGO")}
            for arm in ("native", "off", "on", "on-probe"):
                for field in ("source", "binary", "native"):
                    require_sha256(builds[arm][field], f"{arm}/{field}")
                if type(builds[arm]["sites"]) is not int:
                    raise ValueError(f"{arm}: expected an integer site count")
            if (data["probe"] != probe or type(data["events"]) is not int
                    or (data["small"], data["large"]) != (small, large)
                    or builds["native"]["settings"] != {key: "0"}
                    or builds["on-probe"]["settings"] != probe_settings
                    or builds["on-probe"]["sites"] != builds["on"]["sites"]
                    or builds["on"]["native"] == builds["off"]["native"]
                    or len({builds[a]["source"] for a in ("native", "off", "on", "on-probe")}) != 1):
                raise ValueError("missing ordinary array execution or unmatched images")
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
        label = extra.lower().replace("_", "-") + "-" + name if extra else name
        storage_panel(data, arms, label, panel)


def storage_panel(data, arms, label, panel):
    blocks = data["blocks_ms"]
    for i, block in enumerate(blocks):
        order = [arms[(i // 2 + j) % 4] for j in (0, 1, 3, 2)]
        if list(block) != (order[::-1] if i % 2 else order):
            raise ValueError(f"unexpected launch order: {label}/{i}")
    if sum(b["on"] < b["off"] for b in blocks) != data["wins"]:
        raise ValueError(f"paired win count mismatch: {label}")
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
    group.add_argument("--name-layouts", action="store_true")
    group.add_argument("--forward", action="store_true")
    group.add_argument("--indices", action="store_true")
    group.add_argument("--reuse", action="store_true")
    group.add_argument("--induction", action="store_true")
    group.add_argument("--array-induction", action="store_true")
    group.add_argument("--array-reuse", action="store_true")
    group.add_argument("--array-reuse-entry", action="store_true")
    group.add_argument("--array-transfer", action="store_true")
    group.add_argument("--nested", action="store_true")
    group.add_argument("--shadow", action="store_true")
    group.add_argument("--variants", action="store_true")
    args = parser.parse_args()
    export(**vars(args))

"""AI-authored offline CSV export of a timed --predicates results.json."""
import argparse
import csv
import json
from pathlib import Path
import re
import statistics
import sys

from wpo_aot_loops import AOT_ARMS, KERNELS, PEER_ARMS, PREDICATE_ARMS, orders


LINKED_ARMS = AOT_ARMS + PREDICATE_ARMS
ARMS = LINKED_ARMS + PEER_ARMS
MACHINE_ARMS = ("machine", "trained", *PREDICATE_ARMS)
COLD_BUILDS = ("cold", "cold-predicates")
PREDICATE_BUILDS = (*PREDICATE_ARMS, "cold-predicates")
OPTIONS = dict(arm64=False, nan_chain=False, verify_only=False, fast=False,
               copies=False, recovery=False, predicates=True)
WORK = dict(n=20000, calls=512, warmup=64, train_n=500, train_calls=64)
METADATA = ("revision", "compiler", "platform", "cpus", *WORK)
LOAD_FIELDS = ("load_before", "load_after")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def fields(value, keys, label):
    require(isinstance(value, dict) and value.keys() == set(keys), f"{label}: unexpected fields")
    return value


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, f"duplicate JSON key: {key}")
        result[key] = value
    return result


def hex_digest(value, length):
    return isinstance(value, str) and re.fullmatch(rf"[0-9a-f]{{{length}}}", value) is not None


def finite_nonnegative(value):
    return type(value) in (int, float) and 0 <= value <= sys.float_info.max


def positive_ms(value):
    return finite_nonnegative(value) and value > 0


def validate_builds(builds):
    names = LINKED_ARMS + COLD_BUILDS
    fields(builds, (*names, *(f"probe-{arm}" for arm in names)), "builds")
    for prefix in ("", "probe-"):
        for arm in names:
            label = prefix + arm
            predicate = arm in PREDICATE_BUILDS
            keys = ["binary", "generated", "weighted_sites", "bytes"]
            if predicate:
                keys.append("predicate_values")
            build = fields(builds[label], keys, label)
            for key in ("binary", "generated"):
                require(hex_digest(build[key], 64), f"{label}: invalid {key} SHA-256")
            require(type(build["bytes"]) is int and build["bytes"] > 0,
                    f"{label}: invalid binary size")
            weights = fields(build["weighted_sites"],
                             KERNELS if arm in MACHINE_ARMS + COLD_BUILDS else (),
                             f"{label} weighted_sites")
            trained = arm in ("trained", "trained-predicates")
            require(all(type(weight) is int and (weight > 0 if trained else weight == 0)
                        for weight in weights.values()), f"{label}: invalid weighted_sites")
            if predicate:
                count = build["predicate_values"]
                # The runner requires one nonempty predicate selection per kernel.
                require(type(count) is int and count >= len(KERNELS),
                        f"{label}: invalid predicate_values")
                boxed = builds[prefix + arm.removesuffix("-predicates")]
                require(build["generated"] != boxed["generated"],
                        f"{label}: generated hash matches boxed build")

    for arm in names:
        build, probe = builds[arm], builds[f"probe-{arm}"]
        for key in ("weighted_sites", "predicate_values"):
            require(build.get(key) == probe.get(key), f"{arm}: {key} differs between timed and probe builds")
    require(builds["trained"]["weighted_sites"] == builds["trained-predicates"]["weighted_sites"],
            "trained arms: weighted_sites differ between boxed and predicate builds")
    require(builds["machine-predicates"]["predicate_values"] == builds["cold-predicates"]["predicate_values"],
            "untrained predicate builds: predicate_values differ")


def validate(report):
    fields(report, (*METADATA, "options", "arms", "builds", "probes", "checksum", "blocks", "median_ms"),
           "results")
    options = fields(report["options"], OPTIONS, "options")
    require(all(options[key] is expected for key, expected in OPTIONS.items()),
            "options: expected the timed --predicates comparison")
    require(hex_digest(report["revision"], 40), "invalid revision")
    require(hex_digest(report["compiler"], 64), "invalid compiler SHA-256")
    require(isinstance(report["platform"], str) and bool(report["platform"]), "invalid platform")
    cpus = report["cpus"]
    require(cpus is None or (type(cpus) is int and cpus > 0), "invalid cpus")
    for key, expected in WORK.items():
        require(type(report[key]) is int and report[key] == expected, f"unexpected {key}: expected {expected}")
    require(report["arms"] == list(ARMS), "unexpected linked or peer arms")
    checksums = fields(report["checksum"], KERNELS, "checksum")
    require(all(hex_digest(bits, 16) for bits in checksums.values()), "invalid checksum bits")

    validate_builds(report["builds"])
    probes = fields(report["probes"], LINKED_ARMS, "probes")
    for arm, probe in probes.items():
        expected = report["calls"] + report["warmup"] if arm in MACHINE_ARMS else 0
        hits = fields(probe, KERNELS, f"{arm} probe")
        require(all(type(hit) is int and hit == expected for hit in hits.values()),
                f"{arm}: expected {expected} machine hits per kernel")

    blocks = report["blocks"]
    expected_orders = list(orders(ARMS))
    require(isinstance(blocks, list) and len(blocks) == len(expected_orders),
            f"expected {len(expected_orders)} timing blocks")
    for index, (block, expected_order) in enumerate(zip(blocks, expected_orders), 1):
        label = f"block {index}"
        fields(block, ("order", "ms", *LOAD_FIELDS), label)
        require(block["order"] == expected_order, f"{label}: unexpected arm order")
        for key in LOAD_FIELDS:
            load = block[key]
            require(isinstance(load, list) and len(load) == 3 and all(map(finite_nonnegative, load)),
                    f"{label}: invalid {key} load averages")
        for arm, times in fields(block["ms"], ARMS, f"{label} timings").items():
            fields(times, KERNELS, f"{label}/{arm} timings")
            require(all(map(positive_ms, times.values())), f"{label}/{arm}: invalid elapsed ms")

    medians = fields(report["median_ms"], KERNELS, "median_ms")
    for kernel, arm_medians in medians.items():
        for arm, median in fields(arm_medians, ARMS, f"{kernel} median_ms").items():
            expected = statistics.median(block["ms"][arm][kernel] for block in blocks)
            require(positive_ms(median) and median == expected, f"{kernel}/{arm}: invalid median_ms")


def export(results, destination):
    """Write validated samples; predicate_values is the whole-image total."""
    report = json.loads(results.read_text(encoding="utf-8"), object_pairs_hook=unique_object)
    validate(report)
    evidence = [report[key] for key in METADATA]
    with destination.open("x", encoding="utf-8", newline="") as output:
        writer = csv.writer(output, lineterminator="\n")
        writer.writerow([
            *METADATA, "block", "position", "arm", "kernel", "elapsed_ms", "median_ms",
            "checksum", "machine_hits", "weighted_sites", "predicate_values",
            "binary_sha256", "generated_sha256", "binary_bytes",
            "probe_binary_sha256", "probe_generated_sha256", "probe_binary_bytes",
            *(f"{key}_{span}m" for key in LOAD_FIELDS for span in (1, 5, 15)),
        ])
        for index, block in enumerate(report["blocks"], 1):
            for position, arm in enumerate(block["order"], 1):
                build = report["builds"].get(arm, {})
                probe = report["builds"].get(f"probe-{arm}", {})
                hashes = [receipt.get(key) for receipt in (build, probe)
                          for key in ("binary", "generated", "bytes")]
                hits = report["probes"].get(arm, {})
                for kernel in KERNELS:
                    writer.writerow([
                        *evidence, index, position, arm, kernel, block["ms"][arm][kernel],
                        report["median_ms"][kernel][arm], report["checksum"][kernel], hits.get(kernel),
                        build.get("weighted_sites", {}).get(kernel, 0) if build else None,
                        build.get("predicate_values", 0) if build else None,
                        *hashes, *block["load_before"], *block["load_after"],
                    ])


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("results", type=Path, metavar="RESULTS_JSON")
    parser.add_argument("destination", type=Path, metavar="CSV")
    args = parser.parse_args(argv)
    try:
        export(args.results, args.destination)
    except (OSError, ValueError, csv.Error) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")


if __name__ == "__main__":
    main()

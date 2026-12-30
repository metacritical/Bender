"""Verify a Mandelbrot machine-capture directory or archive offline.

AI-authored by OpenAI GPT-6.2 Sol Fast.

    python3 -B bench/wpo_machine_capture_report.py --verify CAPTURE --csv NEW_CSV

ZIP and tar archives may contain one enclosing directory. The runner retains
the oracle PBMs and records hashes for checked stdout. The ordinary WPO arm
uses default S1A: machine-recovery/wpo is a comparison of whole configurations.
The frame arms share S1A=0; the helper-enabled runs are untimed probes.
The ARM64 registers panel also verifies and exports per-leaf frame and instruction counts.
Pass --arm64-registers to require that panel when verifying.
Pass --arm64-edges to require the matched off/on panel and recheck its retained
stdout and physical leaf change. Inactive captures export no speed ratios.
Run verifier regressions with `make test-wpo-machine-capture-report` (Python 3).
"""

import argparse
import csv
import hashlib
import json
from pathlib import Path, PurePosixPath
from statistics import median
import tarfile
from tempfile import TemporaryDirectory
from zipfile import BadZipFile, ZipFile, is_zipfile

from wpo_machine_captures import (
    ARM64_ARCHES, ARM64_BASE, ARM64_EDGE_ARMS, ARM64_EDGE_CONTRASTS, ARM64_LEAF_FIELDS,
    ARM64_REGISTER_AOT_ARMS, ARM64_REGISTER_CONTRASTS, BENDER, CONTRASTS, FIXTURE,
    FORCED, HOT, ROOT, SIZES, SOURCE, C_SOURCE, build_flags, capture_orders, check_pbm,
    edge_status, linked_capture_arm64, panel_settings, pbm_reference, selection,
)
from wpo_table_report import (
    fields, file_bytes, finite, matches, original_path, require, same_record, unique_object,
    zip_reader,
)


SOURCE_NAME, C_NAME, FIXTURE_NAME = (path.relative_to(ROOT) for path in (SOURCE, C_SOURCE, FIXTURE))
SOURCE_NAMES = (SOURCE_NAME, C_NAME, FIXTURE_NAME)
LOADS = ("load_before", "load_after")
CSV_COLUMNS = (
    "revision", "bender_version", "compiler_sha256", "platform", "clang_target",
    "n", "block", "position", "arm", "elapsed_ms", "median_ms", "s1a",
    "pbm_sha256", "binary_sha256", "native_c_sha256", "probe_binary_sha256",
    "capture_guards", "arm64_emitted", "arm64_linked",
    "normal_machine_hits", "forced_machine_hits", "helper_enabled_machine_hits",
    *(f"{key}_{span}m" for key in LOADS for span in (1, 5, 15)),
)


def csv_ratios(contrasts):
    return tuple(f"{stat}_{a}/{b}" for a, b in contrasts for stat in ("paired_ratio", "median_paired_ratio"))


CSV_HEADER = (*CSV_COLUMNS, *csv_ratios(CONTRASTS))
ARM64_REGISTER_CSV_HEADER = (*CSV_COLUMNS, *csv_ratios(ARM64_REGISTER_CONTRASTS), *ARM64_LEAF_FIELDS)
ARM64_EDGE_FIELDS = ("instruction_count", "leaf_sha256")
ARM64_EDGE_CSV_HEADER = (*CSV_COLUMNS, *csv_ratios(ARM64_EDGE_CONTRASTS), *ARM64_LEAF_FIELDS,
                        *ARM64_EDGE_FIELDS, "linked_leaf_sha256", "forced_machine_misses", "edge_status")


def load_json(data):
    return json.loads(data, object_pairs_hook=unique_object)


def tar_reader(archive):
    members = {}
    for info in archive.getmembers():
        name = info.name.removesuffix("/").removeprefix("./")
        if name == "." and info.isdir():
            continue
        require(all(part not in ("", ".", "..") for part in name.split("/"))
                and not any(char in name for char in "\\:\0")
                and (info.isfile() or info.isdir()) and name not in members,
                f"unsafe or duplicate tar member: {info.name!r}")
        members[name] = info
    for name in members:
        for parent in PurePosixPath(name).parents:
            entry = members.get(str(parent))
            require(entry is None or entry.isdir(), f"tar file used as a directory: {parent}")
    roots = {name.split("/", 1)[0] for name in members}
    prefix = next(iter(roots)) + "/" if len(roots) == 1 and "results.json" not in members else ""

    def read(name):
        info = members.get(prefix + str(name))
        require(info is not None and info.isfile(), f"{name}: missing tar artifact")
        with archive.extractfile(info) as stream:
            return stream.read()

    return read


def fingerprint(receipt, name):
    require(receipt["file"] == name, f"{name}: wrong artifact path")
    require(type(receipt["bytes"]) is int and receipt["bytes"] > 0
            and matches(receipt["sha256"], r"[0-9a-f]{64}"), f"{name}: invalid fingerprint")


def checked(receipt, name, read):
    fields(receipt, ("file", "bytes", "sha256"), name)
    fingerprint(receipt, name)
    data = read(name)
    require(len(data) == receipt["bytes"] and hashlib.sha256(data).hexdigest() == receipt["sha256"],
            f"{name}: size or SHA-256 mismatch")
    return data


def checked_stdout(receipt, name, read, size, oracle):
    check_pbm(size, checked(receipt, name, read), oracle, name)


def validate_environment(env):
    tools = original_path(env["BENDER_TOOLS"], "BENDER_TOOLS")
    cache = original_path(env["XDG_CACHE_HOME"], "XDG_CACHE_HOME")
    cc = str(original_path(env["CC"], "CC"))
    require(tools.name == "tools" and cache.name == "cache", "unexpected tools or cache path")
    require(env == dict(CC=cc, LC_ALL="C", BENDER_NO_PROFILE="1", BENDER_JIT="off",
                        BENDER_NUM_THREADS="1", BENDER_LANES="0", BENDER_TIMESLICE="0",
                        BENDER_TOOLS=str(tools), XDG_CACHE_HOME=str(cache)), "unexpected environment")
    return tools.parent, cache.parent, cc


def validate_builds(read, builds, env, target, aot_arms, arms, *, arm64_registers):
    root, out, cc = validate_environment(env)
    labels = (*arms, *(f"probe-{arm}" for arm in aot_arms))
    fields(builds, labels, "builds")
    arm64_target = target.split("-", 1)[0] in ARM64_ARCHES
    require(not arm64_registers or arm64_target, "ARM64 registers panel requires an AArch64 Clang target")
    arm64_edges = arms == ARM64_EDGE_ARMS
    require(not arm64_edges or arm64_target, "ARM64 edges panel requires an AArch64 Clang target")
    plans = {}
    # The runner's selection reader takes a directory. Stage only its two text inputs.
    with TemporaryDirectory(prefix="wpo-machine-report-") as temporary:
        directory = Path(temporary)
        for label in labels:
            build = builds[label]
            checked(build["binary"], label, read)
            log = checked(build["log"], f"{label}.log", read)
            image = str(out / label)
            if label == "c":
                fields(build, ("binary", "argv", "env", "log"), label)
                argv = [cc, "-std=c11", "-O3", "-fno-fast-math", "-ffp-contract=off",
                        str(root / C_NAME), "-o", image]
                require(build["argv"] == argv and build["env"] == {}, f"{label}: wrong build")
                continue

            arm = label.removeprefix("probe-")
            probe = arm != label
            argv = [str(root / BENDER.relative_to(ROOT)), "build", str(root / SOURCE_NAME),
                    "--production", "--no-pgo", "--no-jit", "--no-incremental", "-o", image]
            flags = build_flags(arm, aot_arms[arm], probe)
            require(build["argv"] == argv and build["env"] == flags, f"{label}: wrong build")
            native = checked(build["native_c"], f"{label}-native/native.c", read)
            require((b"bender_native_work_event(" in native) == probe,
                    f"{label}: wrong work-site instrumentation")
            (directory / "native.c").write_bytes(native)
            manifest = "native-executors.txt"
            (directory / manifest).write_bytes(read(f"{label}-native/{manifest}"))
            plan = selection(directory, log.decode(errors="replace"), arm,
                             arm64_registers=arm64_registers)
            require(same_record(build["plan"], plan), f"{label}: machine selection mismatch")
            require(bool(plan["machine_frame"]) == bool(aot_arms[arm][2]),
                     f"{label}: unexpected {HOT} frame selection")
            need_link = arm64_target and (
                plan["arm64_requested"] if arm64_registers or arm64_edges else arm == ARM64_BASE)
            keys = ("binary", "argv", "env", "log", "native_c", "plan", "linked_arm64")
            fields(build, (*keys, "disassembly") if need_link else keys, label)
            linked = None
            if need_link:
                require(plan["arm64_emitted"], f"{label}: missing ARM64 emission")
                disassembly = checked(build["disassembly"], f"{label}.disassembly", read)
                linked = linked_capture_arm64(disassembly.decode(), plan, label)
            require(same_record(build["linked_arm64"], linked), f"{label}: linked ARM64 proof mismatch")
            if probe:
                require(plan == plans[arm], f"{label}: selection differs from timed build")
            else:
                plans[arm] = plan
    return root / SOURCE_NAME


def validate_probe(read, sample, mode, arm, size, plan, source, pbm_sha, arm_runtime, *,
                   arm64_registers, oracle):
    label = f"probe-{arm}-{size}-{mode}"
    arm64_edges = arm in ARM64_EDGE_ARMS
    keys = ("work_profile", "sites", "entry_sites", "mandel_iter_machine_hits",
            "all_machine_hits", "runtime", "stdout_sha256")
    fields(sample, (*keys, "stdout") if arm64_edges else keys, label)
    runtime = {} if mode == "helper-enabled" else arm_runtime
    if mode == "forced":
        runtime = {**runtime, **FORCED}
    require(sample["runtime"] == runtime and sample["stdout_sha256"] == pbm_sha,
            f"{label}: incorrect runtime or PBM hash")
    if arm64_edges:
        checked_stdout(sample["stdout"], f"{label}.pbm", read, size, oracle)
    profile = load_json(checked(sample["work_profile"], f"{label}.json", read))
    fields(profile, ("schema", "deterministic", "advisory_gc", "top_native_ops", "top_vm_exits"), label)
    require(type(profile["schema"]) is int and profile["schema"] == 1
            and isinstance(profile["deterministic"], dict) and profile["deterministic"],
            f"{label}: invalid work profile")
    sites = load_json(checked(sample["sites"], f"{label}.json.sites.json", read))
    require(all(type(sites[key]) is int and sites[key] == value
                for key, value in (("schema", 1), ("dropped", 0), ("truncated", 0)))
            and isinstance(sites["sites"], list) and sites["sites"],
            f"{label}: missing or incomplete work-site telemetry")
    hot, total = [], 0
    for row in sites["sites"]:
        hits, misses = row["machine_hits"], row["machine_misses"]
        require(all(type(count) is int and count >= 0 for count in (hits, misses)),
                f"{label}: invalid machine event counts")
        total += hits
        if row["name"] == HOT and (hits or misses):
            require(row["source"] == str(source) and all(
                type(row[key]) is int and row[key] == value
                for key, value in (("pc", 0), ("word", plan["entry_word"]), ("words", plan["word_count"]))),
                f"{label}: machine event is not at the original {HOT} entry")
            hot.append(row)
    expected = size * size if plan["capture_guards"] and mode == "normal" else 0
    require(len(hot) <= 1 and sum(row["machine_hits"] for row in hot) == expected,
            f"{label}: expected {expected} {HOT} machine hits")
    require(mode != "forced" or total == 0, f"{label}: forced deopt recorded machine hits")
    if arm64_registers or arm64_edges:
        require(total == expected, f"{label}: unexpected machine hits outside {HOT}")
    if arm64_edges:
        misses = sum(row["machine_misses"] for row in hot)
        require(misses == (size * size if mode == "forced" else 0),
                f"{label}: unexpected {HOT} machine_misses={misses}")
    require(same_record(sample["entry_sites"], hot)
            and same_record(sample["mandel_iter_machine_hits"], expected)
            and same_record(sample["all_machine_hits"], total), f"{label}: probe summary mismatch")


def check_numbers(record, expected, label):
    fields(record, expected, label)
    require(all(finite(value) and value > 0 and value == expected[key] for key, value in record.items()),
            f"{label}: invalid timing summary")


def validate_timings(read, entry, size, oracle, verify_only, arms, contrasts):
    blocks = entry["blocks"]
    schedule = [] if verify_only else list(capture_orders(arms))
    arm64_edges = arms == ARM64_EDGE_ARMS
    require(isinstance(blocks, list) and len(blocks) == len(schedule),
            f"N={size}: expected {len(schedule)} timing blocks")
    for index, (block, order) in enumerate(zip(blocks, schedule), 1):
        label = f"N={size}/block {index}"
        keys = ("order", "ms", "paired_ratios", *LOADS)
        fields(block, (*keys, "stdout") if arm64_edges else keys, label)
        require(block["order"] == order, f"{label}: wrong balanced arm order")
        for key in LOADS:
            values = block[key]
            require(isinstance(values, list) and len(values) == 3 and
                    all(finite(value) and value >= 0 for value in values), f"{label}: invalid {key}")
        ms = block["ms"]
        fields(ms, arms, f"{label} timings")
        require(all(finite(value) and value > 0 for value in ms.values()), f"{label}: invalid elapsed ms")
        check_numbers(block["paired_ratios"], {f"{a}/{b}": ms[a] / ms[b] for a, b in contrasts},
                      f"{label} paired ratios")
        if arm64_edges:
            fields(block["stdout"], arms, f"{label} stdout")
            for arm in arms:
                checked_stdout(block["stdout"][arm], f"timed-{size}-{index}-{arm}.pbm", read, size, oracle)
    if blocks:
        check_numbers(entry["median_ms"], {arm: median(block["ms"][arm] for block in blocks)
                                           for arm in arms}, f"N={size} medians")
        ratios = {key: median(block["paired_ratios"][key] for block in blocks)
                  for key in blocks[0]["paired_ratios"]}
        check_numbers(entry["median_paired_ratios"], ratios, f"N={size} median paired ratios")


def capture_rows(read, source_root, compiler_path, revision, verify_only, require_arm64_registers,
                 require_arm64_edges):
    report = load_json(read("results.json"))
    keys = ("schema", "status", "authorship", "scope", "metric", "revision", "platform",
            "logical_cpus", "compiler", "cc", "env", "forced_env", "verify_only", "arms",
            "runtime", "sources", "builds", "inputs")
    arm64_edges = report["arms"] == list(ARM64_EDGE_ARMS)
    fields(report, (*keys, "arm64_edges") if arm64_edges else keys, "results.json")
    require(type(report["schema"]) is int and report["schema"] == 1 and report["status"] == "complete"
            and report["verify_only"] is verify_only, "expected a complete capture in the requested mode")
    sha, compiler, cc = report["revision"], report["compiler"], report["cc"]
    require(matches(sha, r"[0-9a-f]{40}") and (revision is None or revision == sha),
            "unexpected capture revision")
    fields(compiler, ("file", "bytes", "sha256", "version"), "compiler")
    fingerprint(compiler, BENDER.name)
    require(isinstance(compiler["version"], str) and sha[:9] in compiler["version"],
            "Bender version does not match capture revision")
    if compiler_path is not None:
        receipt = {key: compiler[key] for key in ("file", "bytes", "sha256")}
        checked(receipt, BENDER.name, lambda _: compiler_path.read_bytes())
    fields(cc, ("target", "version"), "clang")
    require(matches(cc["target"], r"[a-zA-Z0-9_.]+(?:-[a-zA-Z0-9_.]+)+")
            and isinstance(cc["version"], str) and "clang" in cc["version"].lower(), "invalid Clang metadata")
    require(all(isinstance(report[key], str) and report[key].strip()
                for key in ("platform", "authorship", "scope", "metric")), "missing provenance")
    cpus = report["logical_cpus"]
    require(cpus is None or (type(cpus) is int and cpus > 0), "invalid logical CPU count")
    arm64_registers = report["arms"] == [*ARM64_REGISTER_AOT_ARMS, "c"]
    require(not require_arm64_registers or arm64_registers, "expected an ARM64 registers panel capture")
    require(not require_arm64_edges or arm64_edges, "expected an ARM64 edges panel capture")
    aot_arms, arms, contrasts, runtime = panel_settings(arm64_registers, arm64_edges=arm64_edges)
    require(report["arms"] == list(arms) and report["runtime"] == runtime and report["forced_env"] == FORCED,
             "unexpected arms or S1A/force-deopt settings")
    fields(report["sources"], map(str, SOURCE_NAMES), "original sources")
    sources = {name: checked(report["sources"][str(name)], name.name,
                             lambda _: file_bytes(source_root, name)) for name in SOURCE_NAMES}
    builds = report["builds"]
    source = validate_builds(read, builds, report["env"], cc["target"], aot_arms, arms,
                             arm64_registers=arm64_registers)
    status = None
    if arm64_edges:
        edge_panel = report["arm64_edges"]
        fields(edge_panel, ("host_arch", "status"), "ARM64 edges panel")
        require(edge_panel["host_arch"] in ARM64_ARCHES, "ARM64 edges panel requires a native AArch64 host")
        status = edge_status(builds)
        require(edge_panel["status"] == status, "ARM64 edge activity mismatch")
    fields(report["inputs"], map(str, SIZES), "inputs")
    rows = []
    for size in SIZES:
        entry = report["inputs"][str(size)]
        keys = ("oracle", "checks", "probes", "blocks")
        if arm64_edges:
            keys = (*keys, "stdout")
        fields(entry, keys if verify_only else (*keys, "median_ms", "median_paired_ratios"), f"N={size}")
        oracle = checked(entry["oracle"], f"oracle-{size}.pbm", read)
        check_pbm(size, oracle, pbm_reference(size), f"N={size} oracle")
        if size == 200:
            check_pbm(size, oracle, sources[FIXTURE_NAME], "Game fixture")
        pbm_sha = entry["oracle"]["sha256"]
        require(entry["checks"] == dict.fromkeys(arms, pbm_sha), f"N={size}: arm PBM hashes differ")
        if arm64_edges:
            fields(entry["stdout"], arms, f"N={size} stdout")
            for arm in arms:
                checked_stdout(entry["stdout"][arm], f"{arm}-{size}.pbm", read, size, oracle)
        fields(entry["probes"], aot_arms, f"N={size} probes")
        for arm, samples in entry["probes"].items():
            plan = builds[f"probe-{arm}"]["plan"]
            modes = ("normal", "forced", "helper-enabled") if plan["capture_guards"] else ("normal", "forced")
            fields(samples, modes, f"N={size}/{arm} probe modes")
            for mode in modes:
                validate_probe(read, samples[mode], mode, arm, size, plan, source, pbm_sha, runtime[arm],
                               arm64_registers=arm64_registers, oracle=oracle)
        validate_timings(read, entry, size, oracle, verify_only, arms, () if status == "inactive" else contrasts)
        metadata = (sha, compiler["version"], compiler["sha256"], report["platform"], cc["target"])
        rows.extend(timing_rows(entry, size, builds, metadata, runtime, contrasts, arm64_registers, status))
    if arm64_edges:
        return rows, ARM64_EDGE_CSV_HEADER
    return rows, ARM64_REGISTER_CSV_HEADER if arm64_registers else CSV_HEADER


def timing_rows(entry, size, builds, metadata, runtime, contrasts, arm64_registers, status):
    for index, block in enumerate(entry["blocks"], 1):
        for position, arm in enumerate(block["order"], 1):
            build = builds[arm]
            probe = builds.get(f"probe-{arm}", {})
            samples = entry["probes"].get(arm, {})
            plan = build.get("plan", {})
            leaf = plan.get("arm64_leaf", {})
            row = [
                *metadata, size, index, position, arm, block["ms"][arm], entry["median_ms"][arm],
                runtime[arm].get("BENDER_NATIVE_S1A", "default") if probe else None,
                entry["oracle"]["sha256"], build["binary"]["sha256"],
                build.get("native_c", {}).get("sha256"), probe.get("binary", {}).get("sha256"),
                plan.get("capture_guards"), plan.get("arm64_emitted"),
                bool(build["linked_arm64"]) if plan else None,
                *(samples.get(mode, {}).get("mandel_iter_machine_hits")
                  for mode in ("normal", "forced", "helper-enabled")),
                *block["load_before"], *block["load_after"],
                *(ratios.get(f"{a}/{b}") if arm == a else None
                  for a, b in contrasts for ratios in (block["paired_ratios"], entry["median_paired_ratios"])),
            ]
            if arm64_registers or status:
                row.extend(leaf.get(key) for key in ARM64_LEAF_FIELDS)
            if status:
                forced_misses = sum(site["machine_misses"] for site in samples["forced"]["entry_sites"])
                row.extend([*(leaf[key] for key in ARM64_EDGE_FIELDS),
                            build["linked_arm64"][HOT]["leaf_sha256"], forced_misses, status])
            yield row


def verify(path, output=None, *, source_root=ROOT, compiler_path=None, revision=None, verify_only=False,
           arm64_registers=False, arm64_edges=False):
    """Verify all evidence before optionally creating a new CSV."""
    require(not verify_only or output is None, "CSV export requires a timed capture")
    options = (source_root, compiler_path, revision, verify_only, arm64_registers, arm64_edges)
    if path.is_dir():
        rows, header = capture_rows(lambda name: file_bytes(path, name), *options)
    elif is_zipfile(path):
        with ZipFile(path) as archive:
            rows, header = capture_rows(zip_reader(archive), *options)
    else:
        with tarfile.open(path, "r:*") as archive:
            rows, header = capture_rows(tar_reader(archive), *options)
    if output is not None:
        with output.open("x", encoding="utf-8", newline="") as stream:
            writer = csv.writer(stream, lineterminator="\n")
            writer.writerow(header)
            writer.writerows(rows)
    return rows


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verify", required=True, type=Path, metavar="CAPTURE")
    parser.add_argument("--csv", type=Path, metavar="NEW_CSV", help="export verified timing samples")
    parser.add_argument("--source-root", type=Path, default=ROOT, help="trusted source checkout")
    parser.add_argument("--compiler", type=Path, help="rehash the separately retained Bender driver")
    parser.add_argument("--revision", help="require this exact capture revision")
    parser.add_argument("--verify-only", action="store_true", help="accept a complete untimed capture")
    panel = parser.add_mutually_exclusive_group()
    panel.add_argument("--arm64-registers", action="store_true", help="require the ARM64 registers panel")
    panel.add_argument("--arm64-edges", action="store_true", help="require the ARM64 edges panel")
    args = parser.parse_args(argv)
    try:
        rows = verify(args.verify, args.csv, source_root=args.source_root, compiler_path=args.compiler,
                      revision=args.revision, verify_only=args.verify_only,
                      arm64_registers=args.arm64_registers, arm64_edges=args.arm64_edges)
    except (OSError, ValueError, RuntimeError, TypeError, KeyError, AttributeError, IndexError,
            OverflowError, BadZipFile, tarfile.TarError) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")
    print(f"Verified WPO machine-capture evidence: {len(rows)} timed launches.")


if __name__ == "__main__":
    main()

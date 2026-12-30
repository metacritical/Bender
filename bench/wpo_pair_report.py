"""AI-authored offline verification and CSV export of a macOS arm64 pair-count capture."""
import argparse
import csv
import hashlib
import json
import math
from pathlib import Path, PurePosixPath
import re
import shlex
import statistics
import sys

from wpo_pair_count import (
    AOT_FLAGS, ARMS, CC_OPTIONS, CHECKSUM, METAL, N, NO_TELEMETRY, RET, ROOT,
    check_counts, compare_bodies, linked_bodies, orders, validate_emission,
)


AOT_ARMS = (*ARMS[:3], "probe")
SAMPLE_COLUMNS = ("revision", "block", "iterations", "checksum", "order",
                  *(f"{arm}_ms" for arm in ARMS))
SOURCE_DIR = "bench/pair-count"
JOIN_DIR = "bench/join-length"
SOURCES = ("control.ben", "control.c", "control.lisp", "control.ss")
WITNESS = "test/c/wpo-pair-count-census.c"
RUNTIME = ("bender", "libbender.a", "bender.h")
OBJDUMP = ("/usr/bin/objdump", "-d", "--disassemble-zeroes", "--no-show-raw-insn",
           "--section=__text")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def fields(record, keys, label):
    require(isinstance(record, dict) and record.keys() == set(keys), f"{label}: unexpected fields")


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, f"duplicate JSON key: {key}")
        result[key] = value
    return result


def matches(value, pattern):
    return isinstance(value, str) and re.fullmatch(pattern, value) is not None


def same_record(value, expected):
    """Compare nested receipts without treating bools or floats as integers."""
    if type(value) is not type(expected):
        return False
    if isinstance(expected, dict):
        return value.keys() == expected.keys() and all(same_record(value[k], v) for k, v in expected.items())
    if isinstance(expected, list):
        return len(value) == len(expected) and all(same_record(v, e) for v, e in zip(value, expected))
    return value == expected


def positive_ms(value):
    return type(value) in (int, float) and 0 < value <= sys.float_info.max


def original_path(value, label):
    # Receipt paths are macOS paths even when the verifier runs on Windows.
    require(isinstance(value, str) and "\0" not in value, f"{label}: invalid path")
    path = PurePosixPath(value)
    require(path.root == "/" and path.name and path.as_posix() == value and ".." not in path.parts,
            f"{label}: expected an absolute macOS path")
    return path


def member(directory, name):
    path = directory / name
    require(path.resolve().is_relative_to(directory) and path.is_file(), f"missing capture artifact: {name}")
    return path


def hash_value(value, label):
    require(matches(value, r"[0-9a-f]{64}"), f"{label}: invalid SHA-256")


def checked_bytes(path, expected):
    hash_value(expected, path)
    raw = path.read_bytes()
    require(hashlib.sha256(raw).hexdigest() == expected, f"SHA-256 mismatch: {path}")
    return raw


def evidence(directory, name, record):
    fields(record, ("path", "sha256"), name)
    require(record["path"] == name, f"{name}: unexpected evidence path")
    return checked_bytes(member(directory, name), record["sha256"])


def validate_samples(directory, report):
    schedule = list(orders())
    samples = report["samples"]
    require(isinstance(samples, list) and len(samples) == len(schedule),
            f"expected {len(schedule)} timing blocks")
    with member(directory, "timings.csv").open(encoding="utf-8", newline="") as stream:
        rows = csv.reader(stream, strict=True)
        require(next(rows, None) == list(SAMPLE_COLUMNS), "timings.csv: unexpected columns")
        for number, (sample, order) in enumerate(zip(samples, schedule), 1):
            label = f"block {number}"
            fields(sample, SAMPLE_COLUMNS, label)
            identity = (report["revision"], number, N, CHECKSUM, " ".join(order))
            require(all(same_record(sample[key], expected) for key, expected in zip(SAMPLE_COLUMNS, identity)),
                    f"{label}: unexpected revision, work, checksum or launch order")
            times = [sample[key] for key in SAMPLE_COLUMNS[5:]]
            require(all(map(positive_ms, times)), f"{label}: invalid elapsed ms")
            row = next(rows, [])
            require(len(row) == len(SAMPLE_COLUMNS) and row[:5] == list(map(str, identity))
                    and list(map(float, row[5:])) == times, f"{label}: timings.csv disagrees with results.json")
        require(next(rows, None) is None, "timings.csv: extra timing rows")

    medians, wins = report["median_ms"], report["wins"]
    fields(medians, ARMS, "median_ms")
    fields(wins, set(ARMS) - {"count"}, "wins")
    for arm in ARMS:
        key = f"{arm}_ms"
        require(positive_ms(medians[arm]) and medians[arm] == statistics.median(row[key] for row in samples),
                f"{arm}: incorrect median_ms")
        if arm != "count":
            require(same_record(wins[arm], sum(row["count_ms"] < row[key] for row in samples)),
                    f"{arm}: incorrect paired wins")


def original_layout(commands):
    require(isinstance(commands, list) and len(commands) > 2, "missing command receipts")
    native = commands[2]
    fields(native, ("argv", "settings"), "native build command")
    argv = native["argv"]
    require(isinstance(argv, list) and len(argv) >= 2, "missing native build argv")
    cli = original_path(argv[0], "runtime")
    exe = original_path(argv[-1], "capture")
    root, out = cli.parent.parent, exe.parent
    require(cli == root / "build/bender" and exe == out / "native" and not out.is_relative_to(root),
            "unexpected original checkout or capture layout")
    return root, out


def validate_compiler(directory, compiler, compiler_file):
    fields(compiler, ("path", "sha256", "version", "target", "recorder"), "compiler")
    cc = str(original_path(compiler["path"], "compiler"))
    hash_value(compiler["sha256"], "compiler")
    require(isinstance(compiler["version"], str) and re.match(r"^.*\bclang version \S+", compiler["version"]),
            "expected a Clang version")
    require(matches(compiler["target"], r"(?:arm64|aarch64)-apple-(?:darwin|macos)\S*"),
            "expected a macOS arm64 compiler target")
    if compiler_file is not None:
        checked_bytes(compiler_file, compiler["sha256"])
    recorder = evidence(directory, "record-cc", compiler["recorder"])
    prefix = shlex.join([cc, *CC_OPTIONS])
    expected = (f"#!/bin/sh\nset -eu\n"
                f"printf '%s\\0' {prefix} \"$@\" '' >> \"$PAIR_COUNT_CC_TRACE\"\n"
                f"exec {prefix} \"$@\"\n")
    require(recorder == expected.encode("utf-8"), "record-cc: unexpected compiler recorder")
    return cc


def compile_parts(directory, root, exe, arm, cc, build):
    argv = build["compile_argv"]
    include = ["-I", str(root / "build"), "-I", str(root / "src/include")]
    generated = exe.with_name(arm + "-native")
    preprocess = [cc, *CC_OPTIONS, "-E", "-P", *include, str(generated / "native-capability-probe.c")]
    prefix = [cc, *CC_OPTIONS, *AOT_FLAGS]
    if arm != "probe":
        prefix.append(NO_TELEMETRY)
    tags = ("BENDER_AOT_SRC_HASH", "BENDER_AOT_PATH_TAG")
    require(isinstance(argv, list) and len(argv) >= len(prefix) + len(tags),
            f"{arm}: missing compile argv")
    defines = argv[len(prefix):len(prefix) + len(tags)]
    require(all(matches(value, rf'-D{key}="[0-9a-f]{{1,12}}"') for key, value in zip(tags, defines)),
            f"{arm}: unexpected compile tags")
    prefix.extend([*defines, *include])
    inputs = [str(exe.with_suffix(".c")), str(generated / "native.c")]
    tail = [str(root / "build/libbender.a"), *METAL]
    end = ["-lm", "-lpthread", "-o"]
    if argv == [*prefix, *inputs, *tail, "-framework", "IOSurface", *end, str(exe)]:
        tail.extend(["-framework", "IOSurface"])
    tail.extend(end)
    require(argv == [*prefix, *inputs, *tail, str(exe)], f"{arm}: unexpected AOT compile or link arguments")
    trace = evidence(directory, f"{arm}.compiler-argv", build["compiler_trace"])
    expected = "".join("\0".join(args) + "\0\0" for args in (preprocess, argv))
    require(trace == expected.encode("utf-8"), f"{arm}: compiler trace disagrees with expected invocations")
    return prefix, tail


def validate_sites(directory, arm, build, joined):
    log = evidence(directory, f"{arm}.log", build["log"]).decode("utf-8")
    checked_bytes(member(directory, f"{arm}.c"), build["launcher"])
    code = checked_bytes(member(directory, f"{arm}-native/native.c"), build["native"]).decode("utf-8")
    ids = validate_emission(arm, log, code, joined)
    require(build["sites"] == ids, f"{arm}: unexpected pair-count site coverage")
    return ids, code


def validate_linked(directory, exe, build, sites, joined):
    name = exe.name
    checked_bytes(member(directory, name), build["binary"])
    text = evidence(directory, f"{name}.disassembly", build["disassembly"]).decode("utf-8")
    images = re.findall(r"^(.+):\s+file format mach-o arm64$", text, re.M)
    require(images in ([str(exe)], [name]), f"{name}: disassembly names a different linked image")
    linked = linked_bodies(text, sites, joined)
    require(same_record(build["linked_pairs"], linked), f"{name}: linked body receipt disagrees with disassembly")


def validate_builds(directory, root, out, report, cc, source_root, joined):
    builds, probe = report["builds"], report["probe"]
    fields(builds, (*AOT_ARMS, "c"), "builds")
    linked = ("binary", "disassembly", "linked_pairs")
    fields(builds["c"], linked, "c build")
    fields(probe, (*linked, "compile_argv", "source", "counts", "log"), "census")

    compile_conditions = None
    sources, sites_by_arm = {}, {}
    for arm in AOT_ARMS:
        build = builds[arm]
        fields(build, (*linked, "native", "sites", "launcher", "log", "compiler_trace", "compile_argv"), arm)
        prefix, tail = compile_parts(directory, root, out / arm, arm, cc, build)
        conditions = ([flag for flag in prefix if flag != NO_TELEMETRY], tail)
        if compile_conditions is None:
            compile_conditions = conditions
        require(conditions == compile_conditions, f"{arm}: AOT compiler conditions differ across arms")
        sites, sources[arm] = validate_sites(directory, arm, build, joined)
        sites_by_arm[arm] = sites
        validate_linked(directory, out / arm, build, sites, joined)

    sites = sites_by_arm["probe"]
    require(sites == sites_by_arm["count"], "probe and timed sites differ")
    compare_bodies(sources["count"], sources["probe"])
    checked_bytes(source_root / WITNESS, probe["source"])
    tags = [f"-D{prefix}_TAG=nx_{sites[name]}" for name, prefix in zip(RET, ("COUNT", "OBSERVE", "SUM"))]
    prefix, tail = compile_conditions
    census_argv = [*prefix, "-UNDEBUG", "-I", str(out / "probe-native"), *tags,
                   str(out / "count.c"), str(root / WITNESS), *tail, str(out / "census")]
    require(probe["compile_argv"] == census_argv, "census: incorrect compile inputs or flags")
    validate_linked(directory, out / "census", probe, sites, joined)
    counts = check_counts(evidence(directory, "census.log", probe["log"]), joined)
    require(same_record(probe["counts"], counts), "census: counts disagree with the log")
    validate_linked(directory, out / "c", builds["c"], {}, joined)
    active_images = {builds[arm]["binary"] for arm in ("count", "probe")} | {probe["binary"]}
    controls = {builds[arm]["binary"] for arm in ("native", "wpo", "c")}
    require(len(active_images) == 3 and active_images.isdisjoint(controls),
            "pair-count, probe and census must have distinct linked images from each other and the controls")
    return census_argv


def validate_commands(commands, root, out, cc, census_argv, joined):
    index = 0

    def expect(argv, **settings):
        nonlocal index
        require(index < len(commands)
                and commands[index] == dict(argv=list(map(str, argv)), settings=settings),
                f"command {index + 1}: expected {argv[0]}")
        index += 1

    cli, source = root / "build/bender", root / (JOIN_DIR if joined else SOURCE_DIR)
    expect([cc, *CC_OPTIONS, "--version"])
    expect([cc, *CC_OPTIONS, "-dumpmachine"])
    for arm in AOT_ARMS:
        exe = out / arm
        enabled = str(int(arm in ("count", "probe")))
        switches = (dict(BENDER_WPO_PAIR_JOINS="1", BENDER_WPO_JOIN_LENGTH=enabled)
                    if joined else dict(BENDER_WPO_PAIR_COUNT=enabled))
        expect([cli, "build", source / "control.ben", "--no-jit", "--no-pgo", "--no-incremental",
                "--no-wpo" if arm == "native" else "--wpo", "-o", exe],
               **switches,
               BENDER_WPO_AOT_MACHINE="1", BENDER_WPO_SITES=str(int(arm == "probe")),
               XDG_CACHE_HOME=str(out / f"{arm}-cache"), CC=str(out / "record-cc"),
               PAIR_COUNT_CC_TRACE=str(out / f"{arm}.compiler-argv"))
        expect([*OBJDUMP, exe])
    expect(census_argv)
    expect([*OBJDUMP, out / "census"])
    expect([cc, *CC_OPTIONS, "-std=c11", "-O3", "-ffp-contract=off", "-fno-fast-math",
            source / "control.c", "-o", out / "c"])
    expect([*OBJDUMP, out / "c"])
    expect([cli, "--no-jit", source / "control.ben", N])
    expect([out / "census", N])

    launch = {arm: [out / arm, N] for arm in ARMS[:4]}
    launch["sbcl"] = ["sbcl", "--noinform", "--no-userinit", "--no-sysinit", "--script",
                      source / "control.lisp", N]
    if joined:
        expect([cli, "--no-jit", source / "control.ben", "--check"])
        for args in launch.values():
            expect([*args[:-1], "--check"])
        require(index < len(commands) and isinstance(commands[index], dict)
                and isinstance(commands[index].get("argv"), list) and commands[index]["argv"],
                "missing Chez field check")
        chez = original_path(commands[index]["argv"][0], "Chez executable")
        expect([chez, "--script", source / "control.ss", "--check"])
    for arm in (*ARMS[:4], "sbcl"):
        expect(launch[arm])
    require(index < len(commands), "missing Chez warmup command")
    fields(commands[index], ("argv", "settings"), "Chez warmup")
    argv = commands[index]["argv"]
    require(isinstance(argv, list) and argv, "missing Chez command argv")
    launch["chez"] = [original_path(argv[0], "Chez executable"), "--script", source / "control.ss", N]
    if joined:
        require(launch["chez"][0] == chez, "Chez executable changed after field checks")
    expect(launch["chez"])
    for order in orders():
        for arm in order:
            expect(launch[arm])
    require(index == len(commands), "unexpected extra commands")


def verify(directory, *, source_root=ROOT, runtime_dir=None, compiler_file=None, revision=None, joined=False):
    """Verify capture-local files and sources; rehash external binaries if supplied."""
    directory = directory.resolve()
    report = json.loads(member(directory, "results.json").read_text(encoding="utf-8"),
                        object_pairs_hook=unique_object)
    fields(report, ("revision", "version", "runtime", "sources", "calls_per_function", "checksum",
                    "settings", "compiler", "commands", "builds", "platform", "probe",
                    "median_ms", "wins", "samples"), "results.json")
    sha, version = report["revision"], report["version"]
    require(matches(sha, r"[0-9a-f]{40}")
            and matches(version, r"[0-9]+\.[0-9]+\.[0-9]+(?:-[0-9A-Za-z.-]+)?-[0-9a-f]{4,40}")
            and sha.startswith(version.rsplit("-", 1)[-1]),
            "inconsistent revision/version")
    require(revision is None or sha == revision, "capture does not match the expected revision")
    require(matches(report["platform"], r"(?:macOS|Darwin)-[^\r\n]*\barm64\b[^\r\n]*"),
            "expected a macOS arm64 capture")
    require(same_record(report["calls_per_function"], N) and same_record(report["checksum"], CHECKSUM),
            "unexpected work or checksum")
    validate_samples(directory, report)

    root, out = original_layout(report["commands"])
    require(report["settings"] == dict(BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_TIMESLICE="0",
                                       BENDER_QUANTUM_REFILL="0", BENDER_EXECUTOR_LEAF_MIN_CALLS="0",
                                       BENDER_TOOLS=str(root / "tools"), BENDER_SHARED_STACKS="0"),
            "unexpected benchmark settings")
    fields(report["sources"], SOURCES, "sources")
    for source, digest in report["sources"].items():
        checked_bytes(source_root / (JOIN_DIR if joined else SOURCE_DIR) / source, digest)
    fields(report["runtime"], RUNTIME, "runtime")
    for name, digest in report["runtime"].items():
        hash_value(digest, name)
        if runtime_dir is not None:
            checked_bytes(runtime_dir / name, digest)
    cc = validate_compiler(directory, report["compiler"], compiler_file)
    census_argv = validate_builds(directory, root, out, report, cc, source_root, joined)
    validate_commands(report["commands"], root, out, cc, census_argv, joined)
    return report


def export(directory, destination, **inputs):
    report = verify(directory, **inputs)
    with destination.open("x", encoding="utf-8", newline="") as stream:
        writer = csv.writer(stream, lineterminator="\n")
        writer.writerow(["revision", "version", "platform", "compiler_sha256", "block", "position", "arm",
                         "iterations", "checksum", "elapsed_ms", "median_ms", "count_wins_vs_arm",
                         "binary_sha256", "native_sha256", *(f"{name}_instructions" for name in RET)])
        for sample, order in zip(report["samples"], orders()):
            for position, arm in enumerate(order, 1):
                build = report["builds"].get(arm, {})
                linked = build.get("linked_pairs", {})
                writer.writerow([
                    report["revision"], report["version"], report["platform"], report["compiler"]["sha256"],
                    sample["block"], position, arm, sample["iterations"], sample["checksum"],
                    sample[f"{arm}_ms"], report["median_ms"][arm], report["wins"].get(arm),
                    build.get("binary"), build.get("native"),
                    *(linked[name]["instructions"] if name in linked else 0 if build else None for name in RET),
                ])


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, metavar="CAPTURE_DIR")
    parser.add_argument("destination", type=Path, nargs="?", metavar="NEW_CSV",
                        help="if omitted, verify without writing CSV")
    parser.add_argument("--source-root", type=Path, default=ROOT,
                        help="tree containing the control and census sources (default: this checkout)")
    parser.add_argument("--runtime-dir", type=Path, help="rehash retained bender, libbender.a and bender.h")
    parser.add_argument("--compiler-file", type=Path, help="rehash a retained compiler executable")
    parser.add_argument("--revision", help="require this exact capture revision")
    parser.add_argument("--joined", action="store_true", help="require the joined-length workload")
    args = parser.parse_args(argv)
    inputs = dict(source_root=args.source_root, runtime_dir=args.runtime_dir,
                   compiler_file=args.compiler_file, revision=args.revision, joined=args.joined)
    try:
        if args.destination is None:
            verify(args.directory, **inputs)
        else:
            export(args.directory, args.destination, **inputs)
    except (ValueError, OSError, csv.Error) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")


if __name__ == "__main__":
    main()

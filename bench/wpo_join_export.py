"""AI-authored offline export of a clean --pair-joins --measure capture."""
import argparse
import csv
import hashlib
import io
import json
import math
from pathlib import Path, PurePosixPath
import re

from wpo_join_report import control, summarize


BLOCKS = 12
CALLS = 20_000
CHECKSUM = 200_040_000
ARMS = ("off", "on")
RUNS = ("stock", "scheduled", "forced", "batch")
SITES = ("diamond", "divide-join")
COUNTS = ("entries", "native_ops", "truthy", "falsey")
RUNTIME = ("bender", "libbender.a", "bender.h")
C_SOURCE = "wpo_join_control.c"
STANDALONE_FILES = (C_SOURCE, "join-control", "joins.csv", "control.csv")
AOT_SOURCE = "test/fixtures/wpo-aot-join.ben"
AOT_FILES = (AOT_SOURCE, "aot.csv", "probe", *ARMS,
             *(f"{name}-native/native.c" for name in ("probe", *ARMS)))
CSV_COLUMNS = [
    "revision", "block", "standalone_order", "aot_order", "calls", "checksum",
    "standalone_vm_ms", "standalone_machine_c_ms", "c_unpaired_ms", "aot_off_ms", "aot_on_ms",
    "standalone_vm_hits", "standalone_vm_misses", "standalone_machine_c_hits",
    "standalone_machine_c_misses",
]
PROBE_COLUMNS = [
    f"aot_probe_{run}_{site.replace('-', '_')}_{count}"
    for run in RUNS for site in SITES for count in COUNTS
]


def unique_object(pairs):
    obj = {}
    for key, value in pairs:
        if key in obj:
            raise ValueError(f"duplicate receipt key: {key}")
        obj[key] = value
    return obj


def receipt(path, fields):
    obj = json.loads(path.read_text(encoding="utf-8"), object_pairs_hook=unique_object)
    if not isinstance(obj, dict) or obj.keys() != set(fields):
        raise ValueError(f"invalid {path.name} receipt fields")
    return obj


def validate_hashes(hashes, names, label):
    if (not isinstance(hashes, dict) or hashes.keys() != set(names)
            or any(not isinstance(value, str) or not re.fullmatch(r"[0-9a-f]{64}", value)
                   for value in hashes.values())):
        raise ValueError(f"invalid {label} hashes")


def read_retained(directory, hashes, names, label):
    validate_hashes(hashes, names, label)
    samples = {}
    for name in names:
        data = (directory / name).read_bytes()
        if hashlib.sha256(data).hexdigest() != hashes[name]:
            raise ValueError(f"hash mismatch: {name}")
        if name.endswith(".csv"):
            samples[name] = data.decode("ascii")
    return samples


def validate_build(build, work):
    revision, compiler = build["revision"], build["compiler"]
    if (not isinstance(revision, str) or not re.fullmatch(r"[0-9a-f]{40}", revision)
            or not isinstance(compiler, str)
            or not re.fullmatch(r"\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?-[0-9a-f]{4,40}", compiler)
            or not revision.startswith(compiler.rsplit("-", 1)[1])):
        raise ValueError("inconsistent build revision and compiler")
    validate_hashes(build["sha256"], RUNTIME, "runtime")
    binary = str(work.parent / "join-control")
    expected = [
        ["make", "NATIVE_EXECUTORS=1", "test-wpo-aot-join", 'ARGS=--out "$$SPEC_RESULTS/aot-joins"'],
        ["/usr/bin/cc", "-std=c99", "-O2", "-ffp-contract=off", "-fno-fast-math",
         "-frounding-math", "-ftrapping-math", "-Wall", "-Wextra", "-Werror",
         f"bench/{C_SOURCE}", "-o", binary],
        ["make", "-s", "NATIVE_EXECUTORS=1", "bench-wpo-join-live"],
        [binary],
    ]
    commands = build["commands"]
    if (not isinstance(commands, list) or len(commands) < 6
            or commands[:2] != [["make", "NATIVE_EXECUTORS=1", "clean"],
                                ["make", "NATIVE_EXECUTORS=1", "-j6", "all"]]
            or commands[-4:] != expected):
        raise ValueError("unexpected clean pair-join measurement commands")


def aot_order(block):
    return ARMS[::-1] if block % 2 else ARMS


def validate_aot_commands(commands, settings):
    if (not isinstance(commands, list) or len(commands) != 13 + 2 * BLOCKS
            or any(not isinstance(command, dict) or command.keys() != {"argv", "overrides"}
                   or not isinstance(command["argv"], list) or not command["argv"]
                   or any(not isinstance(arg, str) or not arg or "\0" in arg
                          for arg in command["argv"])
                   for command in commands)):
        raise ValueError("invalid AOT command receipt")

    cli = PurePosixPath(commands[0]["argv"][0])
    build, checkout = cli.parent, cli.parent.parent
    work = PurePosixPath(commands[1]["argv"][-1]).parent
    if (not cli.is_absolute() or cli.name != "bender" or build.name != "build"
            or not work.is_absolute() or work.name != "aot-joins"
            or work == checkout or checkout in work.parents):
        raise ValueError("unexpected AOT capture paths")
    if settings != dict(BENDER_TOOLS=str(checkout / "tools"), BENDER_NO_PROFILE="1",
                        BENDER_JIT="off", BENDER_TIMESLICE="0", BENDER_QUANTUM_REFILL="0",
                        BENDER_EXECUTOR_LEAF_MIN_CALLS="0", BENDER_WPO_AOT_MACHINE="1",
                        BENDER_WPO_PGO="1", BENDER_WPO_INCREMENTAL="0"):
        raise ValueError("unexpected AOT settings")

    remaining = iter(commands)

    def expect(argv, **overrides):
        command = next(remaining)
        if command != dict(argv=list(map(str, argv)), overrides=overrides):
            raise ValueError(f"unexpected AOT command for {argv[-1]}")

    source = checkout / AOT_SOURCE
    expect([cli, "--no-jit", source])
    for arm in ("probe", *ARMS):
        census = arm == "probe"
        exe = work / arm
        expect([cli, "--aot", source, "--native", "--no-jit", "--no-auto-pgo",
                *(["--native-telemetry"] if census else []), "-c", "-o", exe],
               BENDER_WPO_PAIR_JOINS="0" if arm == "off" else "1")
        link = next(remaining)
        argv = link["argv"]
        prefix = [argv[0], "-std=c99", "-O3", "-fno-trapping-math", "-ffp-contract=off",
                  "-UNDEBUG", "-DBENDER_AOT_NATIVE_INIT", "-I", str(build),
                  "-I", str(checkout / "src/include"), "-I", str(checkout / "src/conf")]
        generated = work / f"{arm}-native"
        if census:
            tags = argv[len(prefix) + 2:len(prefix) + 4]
            if (len(tags) != 2 or not re.fullmatch(r"-DJOIN_TAG=nx_\d+", tags[0])
                    or not re.fullmatch(r"-DDIVIDE_TAG=nx_\d+", tags[1])
                    or tags[0].split("=")[1] == tags[1].split("=")[1]):
                raise ValueError("unexpected AOT census tags")
            prefix += ["-I", str(generated), *tags]
            unit = checkout / "test/c/wpo-aot-join-census.c"
        else:
            prefix += ["-DBENDER_NATIVE_TELEMETRY=0"]
            unit = generated / "native.c"
        prefix += [str(exe.with_suffix(".c")), str(unit), str(build / "libbender.a")]
        libraries = argv[len(prefix):-2]
        if (argv[0].startswith(("-", "@")) or link["overrides"] != {}
                or argv[:len(prefix)] != prefix or argv[-2:] != ["-o", str(exe)]
                or any(any(char.isspace() for char in arg) for arg in libraries)
                or not re.fullmatch(r"(?:(?:-l[\w.+-]+|-framework [\w.]+|-Wl,-B(?:static|dynamic))"
                                    r"(?: |$))+", " ".join(libraries))):
            raise ValueError(f"unexpected AOT link for {arm}; expected separate census and counter-free timings")
        if census:
            verify = dict(BENDER_GC_VERIFY="1", BENDER_HEAP_VERIFY="1")
            expect([exe], **verify)
            expect([exe], **verify, BENDER_TIMESLICE="1", BENDER_SHARED_STACKS="1")
            expect([exe], **verify, BENDER_NATIVE_FORCE_DEOPT="1", BENDER_NATIVE_NO_CONTINUATION="1")
            expect([exe, "time"])

    for arm in ARMS:
        expect([work / arm])
    for block in range(BLOCKS):
        for arm in aot_order(block):
            expect([work / arm, "time"])
    return work


def probe_counts(probes):
    if not isinstance(probes, dict) or probes.keys() != set(RUNS):
        raise ValueError("invalid AOT probe runs")
    values = []
    # One branch instruction, then 6 truthy or 5 falsey instructions,
    # followed by 5 shared instructions. The VM owns RET.
    stock = {"diamond": (3, 2), "divide-join": (1, 2)}
    for run in RUNS:
        sites = probes[run]
        if not isinstance(sites, dict) or sites.keys() != set(SITES):
            raise ValueError(f"invalid AOT probe sites: {run}")
        for site in SITES:
            row = sites[site]
            if (not isinstance(row, dict) or row.keys() != set(COUNTS)
                    or any(type(count) is not int or count < 0 for count in row.values())):
                raise ValueError(f"invalid AOT probe counts: {run}/{site}")
            entries, ops, truthy, falsey = (row[count] for count in COUNTS)
            branches = (truthy, falsey)
            valid = entries >= truthy + falsey and ops == 12 * truthy + 11 * falsey
            if run == "stock":
                valid = valid and branches == stock[site]
            elif run == "forced":
                valid = valid and ops == 0
            elif run == "scheduled":
                # The check fixture calls diamond at most four times on the
                # truthy arm, and either join twice on each other arm.
                valid = valid and truthy <= (4 if site == "diamond" else 2) and falsey <= 2
            elif site == "diamond":
                valid = valid and entries == 2 * CALLS and all(19_800 <= n <= 20_000 for n in branches)
            else:
                valid = valid and entries == 0
            if not valid:
                raise ValueError(f"inconsistent AOT probe counts: {run}/{site}")
            values.extend((entries, ops, truthy, falsey))
    return values


def read_csv(text, validator=None):
    stream = io.StringIO(text, newline="")
    if validator:
        validator(stream)
        stream.seek(0)
    return list(csv.reader(stream, strict=True))


def aot_samples(text):
    rows = read_csv(text)
    if (len(rows) != BLOCKS + 1
            or rows[0] != ["block", "first", "calls", "checksum", "off_ms", "on_ms"]):
        raise ValueError("unexpected AOT CSV layout")
    for block, row in enumerate(rows[1:]):
        if (len(row) != 6
                or row[:4] != [str(block), aot_order(block)[0], str(CALLS), str(CHECKSUM)]):
            raise ValueError(f"unexpected AOT order or work at block {block}")
        if not all(0 < float(t) < math.inf for t in row[4:]):
            raise ValueError(f"invalid AOT timing at block {block}")
    return rows[1:]


def export(directory, destination):
    build = receipt(directory / "build.json", ("revision", "compiler", "sha256", "commands", "pair_join_files"))
    aot_dir = directory / "aot-joins"
    aot = receipt(aot_dir / "aot.json", ("sha256", "probes", "commands", "settings"))
    work = validate_aot_commands(aot["commands"], aot["settings"])
    validate_build(build, work)
    standalone = read_retained(directory, build["pair_join_files"], STANDALONE_FILES, "pair-join file")
    aot_files = read_retained(aot_dir, aot["sha256"], AOT_FILES, "AOT artifact")
    if len({aot["sha256"][arm] for arm in ("probe", *ARMS)}) != 3:
        raise ValueError("expected distinct AOT probe, off, and on binaries")
    pairs = read_csv(standalone["joins.csv"], summarize)[1:]
    controls = read_csv(standalone["control.csv"], control)[1:]
    linked = aot_samples(aot_files["aot.csv"])
    probe = probe_counts(aot["probes"])

    # Align display rows by block index. The C series is unpaired, and the
    # separately collected AOT probe totals describe the capture as a whole.
    with destination.open("x", encoding="ascii", newline="") as stream:
        writer = csv.writer(stream, lineterminator="\n")
        writer.writerow(CSV_COLUMNS + PROBE_COLUMNS)
        for pair, c_sample, aot_sample in zip(pairs, controls, linked):
            block, order, calls, checksum, vm_ms, machine_ms, *hits = pair
            writer.writerow([build["revision"], block, order, aot_sample[1], calls, checksum,
                             vm_ms, machine_ms, c_sample[3], *aot_sample[4:], *hits, *probe])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, metavar="clean-root")
    parser.add_argument("destination", type=Path, metavar="new.csv")
    args = parser.parse_args()
    try:
        export(args.directory, args.destination)
    except (OSError, ValueError, csv.Error) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")

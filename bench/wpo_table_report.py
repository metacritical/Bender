"""Verify archived WPO table-hit captures offline and export scored launches.

AI-authored by OpenAI GPT-6.2 Sol Fast.

    python3 -B bench/wpo_table_report.py --verify CAPTURE_DIR_OR_ZIP --csv NEW_CSV

The default requires all eight timing blocks and exports one row per launch.
ZIP files may contain the capture directly or under one enclosing directory.
Benchmark captures must include the timed hit and probe compiler traces.
Use --verify-only or --regression-only for the corresponding untimed captures.
Run the deterministic verifier regressions with `make test-wpo-table-report`
(Python 3; no native build, Bender, or compiler required).
"""

import argparse
import csv
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import shlex
from statistics import median
from sys import float_info
from zipfile import BadZipFile, ZipFile

from benchmarksgame.game_knucleotide_reference import WIDTHS
from wpo_spec_layout import AOT_FLAGS, C_FLAGS, REGISTRATION, ROOT, WPO


GAME = PurePosixPath("bench/benchmarksgame")
SOURCE = GAME / "k-nucleotide.ben"
C_SOURCE = GAME / "ports/c/k-nucleotide.c"
FIXTURE = PurePosixPath("test/suite-wpo-table-hit.ben")
EXPECTED = {
    1000: GAME / "expected/knucleotide.1000.out",
    400000: GAME / "expected/perf/k-nucleotide.400000.out",
}
SIZES = tuple(EXPECTED)
ARMS = ("ordinary", "reuse", "hit", "c")
FORWARD_ORDERS = (
    ("ordinary", "reuse", "c", "hit"),
    ("reuse", "hit", "ordinary", "c"),
    ("hit", "c", "reuse", "ordinary"),
    ("c", "ordinary", "hit", "reuse"),
)
COMPARISONS = (("reuse", "ordinary"), ("hit", "reuse"), ("hit", "ordinary"), ("hit", "c"))
FIXTURE_BOUNDS = {
    "add": (1, 32), "subtract": (1, 17), "miss": (0, 0), "prototype": (0, 0),
    "weak": (0, 0), "gc": (0, 16), "numeric": (1, 2), "callback": (0, 0),
}
PROBE_FLAG = "-DBENDER_WPO_TABLE_HIT_PROBE"
TRACE_ENV = "BENDER_WPO_TABLE_HIT_CC_TRACE"
NATIVE_FLAGS = ("-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
                "-w", "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_AOT_TRAINED=1", "-DBENDER_NATIVE_TELEMETRY=0")
METAL = ("-framework", "Metal", "-framework", "Foundation", "-framework",
         "MetalPerformanceShaders", "-framework", "MetalPerformanceShadersGraph")
FORCED = {"BENDER_NATIVE_FORCE_DEOPT": "1"}
GC_VERIFICATION = dict.fromkeys(("BENDER_HEAP_VERIFY", "BENDER_GC_VERIFY",
                                "BENDER_GC_VERIFY_OLD_HOLDERS"), "1")
MARKER = b"/* WPO table hit region */"
REUSE_MARKER = b"if (bender_native_table_get_reuse("
COMMIT_LINE = re.compile(rb"wpo-table-hit commits=([1-9][0-9]*)\n")
SHA = r"[0-9a-f]{64}"
TOOLCHAIN = ("bender", "bender.h", "libbender.a")
CSV_HEADER = (
    "revision", "bender", "platform", "block", "position", "n", "arm", "process_ms",
    "median_ms", "load_before_1m", "load_before_5m", "load_before_15m", "load_after_1m",
    "load_after_5m", "load_after_15m", "input_sha256", "stdout_sha256", "stderr_sha256",
    "binary_sha256", "native_c_sha256", "hit_sites", "reuse_sites", "probe_commits",
)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def fields(record, keys, label):
    require(isinstance(record, dict) and record.keys() == set(keys), f"{label}: unexpected fields")


def unique_object(pairs):
    record = dict(pairs)
    require(len(record) == len(pairs), "duplicate JSON key")
    return record


def matches(value, pattern):
    return isinstance(value, str) and re.fullmatch(pattern, value) is not None


def same_record(value, expected):
    if type(value) is not type(expected):
        return False
    if isinstance(expected, list):
        return len(value) == len(expected) and all(same_record(v, e) for v, e in zip(value, expected))
    if isinstance(expected, dict):
        return value.keys() == expected.keys() and all(same_record(value[k], e) for k, e in expected.items())
    return value == expected


def finite(value):
    return type(value) in (int, float) and -float_info.max <= value <= float_info.max


def original_path(value, label):
    require(isinstance(value, str) and "\0" not in value, f"{label}: invalid recorded path")
    path = PurePosixPath(value)
    require(path.root == "/" and path.name and path.as_posix() == value and ".." not in path.parts,
            f"{label}: expected a normalized absolute POSIX path")
    return path


def file_bytes(directory, name):
    # The caller supplies a fixed relative name; check the full directory
    # chain before reading so an extracted archive cannot redirect a member.
    path = directory
    for part in PurePosixPath(name).parts:
        path = path / part
        require(not path.is_symlink(), f"{name}: symlink in artifact path")
    require(path.is_file(), f"{name}: missing artifact")
    return path.read_bytes()


def zip_reader(archive):
    members = {}
    for info in archive.infolist():
        raw = info.orig_filename
        name = raw.removesuffix("/")
        parts = name.split("/")
        kind = (info.external_attr >> 16) & 0o170000
        require(all(part not in ("", ".", "..") for part in parts)
                and not any(char in name for char in "\\:\0")
                and kind in (0, 0o040000 if info.is_dir() else 0o100000)
                and name not in members, f"unsafe or duplicate ZIP member: {raw!r}")
        members[name] = info

    for name in members:
        for parent in PurePosixPath(name).parents:
            entry = members.get(str(parent))
            require(entry is None or entry.is_dir(), f"ZIP file used as a directory: {parent}")

    roots = {name.split("/", 1)[0] for name in members}
    prefix = ""
    if "results.json" not in members and len(roots) == 1:
        prefix = next(iter(roots)) + "/"

    def read(name):
        info = members.get(prefix + str(name))
        require(info is not None and not info.is_dir(), f"{name}: missing ZIP artifact")
        return archive.read(info)

    return read


def fingerprint(receipt, path):
    fields(receipt, ("path", "sha256"), path)
    require(receipt["path"] == str(path), f"{path}: wrong recorded path")
    require(matches(receipt["sha256"], SHA), f"{path}: invalid SHA-256")
    return receipt["sha256"]


def checked_bytes(data, digest, label):
    require(hashlib.sha256(data).hexdigest() == digest, f"{label}: SHA-256 mismatch")
    return data


def compiler_recorder(cc):
    """Record the effective compiler argv without changing its flags."""
    compiler = shlex.quote(cc)
    return (f"#!/bin/sh\nset -eu\n"
            f"printf '%s\\0' {compiler} \"$@\" '' >> \"${TRACE_ENV}\"\n"
            f"exec {compiler} \"$@\"\n").encode("utf-8")


def compiler_invocations(trace):
    commands = trace.decode("utf-8").split("\0\0")
    require(len(commands) > 1 and commands[-1] == "", "unfinished compiler trace")
    return [command.split("\0") for command in commands[:-1]]


def timed_compile(trace, root, cc):
    """Validate the stock timed AOT link before allowing it to be replayed."""
    include = ["-I", str(root / "build"), "-I", str(root / "src/include")]
    commands = compiler_invocations(trace)
    require(len(commands) == 2 and commands[0] == [
        cc, "-E", "-P", *include, "hit-native/native-capability-probe.c",
    ], "timed hit: expected capability check and one compiler/link invocation")
    argv = commands[1]
    flags = [cc, *NATIVE_FLAGS]
    tags = argv[len(flags):len(flags) + 2]
    require(len(tags) == 2 and all(matches(arg, rf'-D{tag}="[0-9a-f]{{1,12}}"')
                                  for arg, tag in zip(tags, ("BENDER_AOT_SRC_HASH", "BENDER_AOT_PATH_TAG"))),
            "timed hit: wrong AOT source or path tag")
    inputs = [*flags, *tags, *include, "hit.c", "hit-native/native.c", str(root / "build/libbender.a")]
    tail = ["-lm", "-lpthread", "-o", "hit"]
    require(argv in ([*inputs, *tail], [*inputs, *METAL, *tail],
                     [*inputs, *METAL, "-framework", "IOSurface", *tail]),
            "timed hit: unexpected compiler inputs or flags")
    return argv


class Capture:
    def __init__(self, read, source_root, environment):
        self.read = read
        self.source_root = source_root
        fields(environment, ("LC_ALL", "CC", "BENDER_NO_PROFILE", "BENDER_JIT", "BENDER_NUM_THREADS",
                             "BENDER_PATH", "BENDER_TOOLS", "XDG_CACHE_HOME"), "environment")
        self.root = original_path(environment["BENDER_TOOLS"], "BENDER_TOOLS").parent
        self.out = original_path(environment["XDG_CACHE_HOME"], "XDG_CACHE_HOME").parent
        self.cc = str(original_path(environment["CC"], "CC"))
        self.cli = str(self.root / "build/bender")
        require(environment == dict(LC_ALL="C", CC=self.cc, BENDER_NO_PROFILE="1", BENDER_JIT="off",
                                    BENDER_NUM_THREADS="1", BENDER_PATH=str(self.root / "lib"),
                                    BENDER_TOOLS=str(self.root / "tools"),
                                    XDG_CACHE_HOME=str(self.out / "cache")), "unexpected environment")

    def artifact(self, receipt, name):
        digest = fingerprint(receipt, self.out / name)
        return checked_bytes(self.read(name), digest, name)

    def source(self, receipt, name):
        digest = fingerprint(receipt, self.root / name)
        return checked_bytes((self.source_root / name).read_bytes(), digest, name)

    def vm_argv(self, source):
        return [self.cli, "--no-jit", str(self.root / source)]

    def builds(self, builds, directory, source, names):
        benchmark = directory == "k-nucleotide"
        fields(builds, (*names, "hit-probe") if benchmark else names, f"{directory}/builds")
        for name in names:
            build = builds[name]
            label = f"{directory}/{name}"
            extra = ("header",) if name == "c" else ("native", "launcher", "hit_sites", "reuse_sites")
            if benchmark and name == "hit":
                extra += ("compiler_trace",)
            fields(build, ("argv", "settings", "source", "log", "binary", *extra), label)
            self.source(build["source"], C_SOURCE if name == "c" else source)
            self.artifact(build["log"], f"{label}.build.log")
            require(self.artifact(build["binary"], label), f"{label}: empty binary")
            if name == "c":
                self.source(build["header"], C_SOURCE.with_name("input.h"))
                argv = [self.cc, *C_FLAGS, str(self.root / C_SOURCE), "-o", "c", "-lm"]
                settings = {}
            else:
                hit = name == "hit"
                argv = [self.cli, "--aot", str(self.root / source), *AOT_FLAGS, "-o", name]
                if not benchmark:
                    argv += ["--ldflags", PROBE_FLAG]
                settings = dict(WPO, BENDER_WPO_SPEC="1", BENDER_WPO_PGO="1",
                                BENDER_WPO_BUDGET="64", BENDER_WPO_INCREMENTAL="0")
                if name != "ordinary":
                    settings["BENDER_WPO_TABLE_REUSE"] = "1"
                if hit:
                    settings["BENDER_WPO_TABLE_HIT"] = "1"
                    if benchmark:
                        settings.update(CC=str(self.out / directory / "record-cc"),
                                        **{TRACE_ENV: str(self.out / directory / "hit.compiler-argv")})
                native = self.artifact(build["native"], f"{label}-native/native.c")
                require(native and self.artifact(build["launcher"], f"{label}.c"), f"{label}: empty generated C")
                sites, reuse = native.count(MARKER), native.count(REUSE_MARKER)
                require(same_record(build["hit_sites"], sites) and bool(sites) == hit, f"{label}: table-hit markers")
                require(same_record(build["reuse_sites"], reuse), f"{label}: table-reuse marker count")
                if benchmark and name in ("ordinary", "reuse"):
                    require(bool(reuse) == (name == "reuse"), f"{label}: unexpected table-reuse emission")
            require(build["argv"] == argv and build["settings"] == settings, f"{label}: wrong build argv or settings")
        require(len({builds[name]["binary"]["sha256"] for name in names}) == len(names),
                f"{directory}: expected distinct binaries")

    def hit_probe_build(self, panel):
        directory = "k-nucleotide"
        builds = panel["builds"]
        hit, probe = builds["hit"], builds["hit-probe"]
        members = ("launcher", "native", "hit_sites", "reuse_sites")
        fields(probe, ("argv", "settings", "log", "binary", "compiler_trace", *members), "hit-probe build")
        require(all(same_record(probe[key], hit[key]) for key in members),
                "hit-probe: must use the timed hit generated C and sites")
        recorder = f"{directory}/record-cc"
        require(self.artifact(panel["compiler_recorder"], recorder) == compiler_recorder(self.cc),
                "hit-probe: unexpected compiler recorder")
        timed = timed_compile(self.artifact(hit["compiler_trace"], f"{directory}/hit.compiler-argv"),
                              self.root, self.cc)
        probe_trace = f"{directory}/hit-probe.compiler-argv"
        expected = [self.cc, PROBE_FLAG, *timed[1:-1], "hit-probe"]
        require(compiler_invocations(self.artifact(probe["compiler_trace"], probe_trace)) == [expected],
                "hit-probe: compiler trace must replay timed hit with only the probe define and output changed")
        require(probe["argv"] == [str(self.out / recorder), *expected[1:]]
                and probe["settings"] == dict(hit["settings"], **{TRACE_ENV: str(self.out / probe_trace)}),
                "hit-probe: wrong compiler argv or settings")
        self.artifact(probe["log"], f"{directory}/hit-probe.build.log")
        require(self.artifact(probe["binary"], f"{directory}/hit-probe"), "hit-probe: empty binary")
        require(all(probe["binary"]["sha256"] != builds[arm]["binary"]["sha256"] for arm in ARMS),
                "hit-probe: expected distinct binaries")

    def launch(self, record, label, argv, expected, *, native=False, sites=0, bounds=(0, 0), n=None,
               arm=None, timed=False):
        extra = ("n", "arm") if n is not None else ()
        counts = ("commits", "commits_per_site") if sites else ()
        timing = ("process_ms",) if timed else ()
        fields(record, ("argv", "exit", "stdout", "stderr", *extra, *counts, *timing), label)
        if n is not None:
            require(same_record(record["n"], n) and record["arm"] == arm, f"{label}: launch order or identity")
        require(record["argv"] == argv and same_record(record["exit"], 0), f"{label}: launch argv or exit status")
        require(self.artifact(record["stdout"], f"{label}.out") == expected, f"{label}: wrong stdout")
        lines = self.artifact(record["stderr"], f"{label}.err").splitlines(keepends=True)
        if native and lines and re.fullmatch(REGISTRATION, lines[0]):
            lines = lines[1:]
        observed = []
        for line in lines:
            match = COMMIT_LINE.fullmatch(line)
            require(match is not None, f"{label}: unexpected stderr")
            observed.append(int(match[1]))
        total = sum(observed)
        require(len(observed) <= sites and bounds[0] <= total <= bounds[1], f"{label}: invalid commit counts")
        if sites:
            require(same_record(record["commits"], total) and same_record(record["commits_per_site"], observed),
                    f"{label}: commit counts disagree with stderr")
        if timed:
            elapsed = record["process_ms"]
            require(finite(elapsed) and elapsed > 0, f"{label}: invalid process_ms")

    def regression(self, report):
        fields(report, ("builds", "results", "force_deopt", "gc_verification"), "regression")
        require(report["force_deopt"] == FORCED and report["gc_verification"] == GC_VERIFICATION,
                "regression: wrong force-deopt or GC verification settings")
        self.builds(report["builds"], "regression", FIXTURE, ("reuse", "hit"))
        sites = report["builds"]["hit"]["hit_sites"]
        # Older source trees had seven fixture modes. Only their verified
        # source digest permits that schedule. AI-authored by OpenAI GPT-6.3 Astra.
        modes = FIXTURE_BOUNDS
        if (report["builds"]["hit"]["source"]["sha256"] ==
                "a13749e0a79e082e099bfbc68a6ee546409f57bb38223d099ec22526106f3093"):
            modes = {key: value for key, value in modes.items() if key != "numeric"}
        fields(report["results"], modes, "regression/results")
        for mode, bounds in modes.items():
            results = report["results"][mode]
            fields(results, ("vm", "reuse", "hit", "forced"), f"regression/{mode}")
            expected = f"{mode} ok\n".encode()
            for arm in ("vm", "reuse", "hit", "forced"):
                image = "hit" if arm == "forced" else arm
                argv = self.vm_argv(FIXTURE) if arm == "vm" else [f"./{image}"]
                self.launch(results[arm], f"regression/{arm}-{mode}", [*argv, mode], expected,
                            native=arm != "vm", sites=sites if image == "hit" else 0,
                            bounds=bounds if arm == "hit" else (0, 0))

    def benchmark(self, panel, timed):
        fields(panel, ("inputs", "expected", "update_limits", "builds", "compiler_recorder", "oracles",
                       "probes", "forced", "checks", "blocks", "summary"), "k-nucleotide")
        sizes = tuple(map(str, SIZES))
        for name in ("inputs", "expected", "update_limits", "oracles", "probes"):
            fields(panel[name], sizes, f"k-nucleotide/{name}")
        expected = {}
        limits = {}
        for n in SIZES:
            key = str(n)
            data = self.artifact(panel["inputs"][key], f"k-nucleotide/input.{n}.fa")
            if n == 1000:
                require(data == (ROOT / GAME / "expected/input.1000.fa").read_bytes(), f"N={n}: noncanonical FASTA")
            else:
                pin = (ROOT / GAME / f"expected/perf/input.{n}.fa.sha256").read_text(encoding="ascii").strip()
                checked_bytes(data, pin, f"N={n}: canonical FASTA")
            expected[n] = self.source(panel["expected"][key], EXPECTED[n])
            require(expected[n] == (ROOT / EXPECTED[n]).read_bytes(), f"N={n}: wrong canonical stdout fixture")
            limits[n] = sum(5 * n - width + 1 for width in WIDTHS)
            require(same_record(panel["update_limits"][key], limits[n]), f"N={n}: wrong update limit")

        self.builds(panel["builds"], "k-nucleotide", SOURCE, ARMS)
        self.hit_probe_build(panel)
        probe = panel["builds"]["hit-probe"]

        def sample(record, phase, n, arm, *, forced=False, timed=False):
            label = f"k-nucleotide/{phase}-{arm}-{n}"
            argv = self.vm_argv(SOURCE) if arm == "vm" else [f"./{arm}"]
            probed = arm == "hit-probe"
            self.launch(record, label, argv, expected[n], native=arm not in ("vm", "c"),
                        sites=probe["hit_sites"] if probed else 0,
                        bounds=(1, limits[n]) if probed and not forced else (0, 0), n=n, arm=arm, timed=timed)

        for n in SIZES:
            sample(panel["oracles"][str(n)], "oracle", n, "vm")
            sample(panel["probes"][str(n)], "check", n, "hit-probe")
        sample(panel["forced"], "forced", SIZES[0], "hit-probe", forced=True)
        checks = panel["checks"]
        require(isinstance(checks, list) and len(checks) == len(SIZES) * len(ARMS), "missing benchmark checks")
        for record, (n, arm) in zip(checks, ((n, arm) for n in SIZES for arm in ARMS)):
            sample(record, "check", n, arm)

        blocks = panel["blocks"]
        schedule = []
        if timed:
            for order in FORWARD_ORDERS:
                schedule.append([(n, arm) for n in SIZES for arm in order])
                schedule.append(list(reversed(schedule[-1])))
        require(isinstance(blocks, list) and len(blocks) == len(schedule),
                f"k-nucleotide: expected {len(schedule)} timing blocks")
        for i, (block, order) in enumerate(zip(blocks, schedule), 1):
            fields(block, ("load_before", "load_after", "runs"), f"block {i}")
            for key in ("load_before", "load_after"):
                load = block[key]
                require(isinstance(load, list) and len(load) == 3 and all(finite(x) and x >= 0 for x in load),
                        f"block {i}: invalid {key}")
            runs = block["runs"]
            require(isinstance(runs, list) and len(runs) == len(order), f"block {i}: incomplete launch order")
            for record, (n, arm) in zip(runs, order):
                sample(record, f"block-{i}", n, arm, timed=True)

        summary = {}
        if timed:
            for n in SIZES:
                rows = [{r["arm"]: r["process_ms"] for r in b["runs"] if r["n"] == n} for b in blocks]
                medians = {arm: median(row[arm] for row in rows) for arm in ARMS}
                comparisons = {}
                for arm, baseline in COMPARISONS:
                    ratio = median(row[arm] / row[baseline] for row in rows)
                    require(finite(ratio) and ratio > 0, f"N={n}: invalid paired ratio")
                    comparisons[f"{arm}_vs_{baseline}"] = dict(
                        wins=sum(row[arm] < row[baseline] for row in rows), median_paired_ratio=ratio)
                require(all(finite(ms) for ms in medians.values()), f"N={n}: invalid median")
                summary[str(n)] = dict(median_ms=medians, comparisons=comparisons)
        require(same_record(panel["summary"], summary), "k-nucleotide: incorrect timing summary")


def capture_rows(read, source_root, runtime_dir, revision, mode):
    report = json.loads(read("results.json"), object_pairs_hook=unique_object)
    keys = ("authorship", "revision", "bender", "platform", "c_compiler", "environment", "toolchain",
            "force_deopt", "regression")
    fields(report, keys if mode == "regression-only" else (*keys, "benchmark"), "results.json")
    sha, version = report["revision"], report["bender"]
    require(matches(sha, r"[0-9a-f]{40}") and (revision is None or sha == revision), "unexpected revision")
    require(matches(version, r"[^\r\n]+") and (mode == "regression-only" or
            (matches(version, r"[^\r\n]+-[0-9a-f]{4,40}") and sha.startswith(version.rsplit("-", 1)[1]))),
            "inconsistent Bender version")
    require(all(isinstance(report[key], str) and report[key].strip()
                for key in ("authorship", "platform", "c_compiler")), "missing provenance")
    require(report["force_deopt"] == FORCED, "wrong force-deopt settings")
    evidence = Capture(read, source_root, report["environment"])
    fields(report["toolchain"], TOOLCHAIN, "toolchain")
    for name, receipt in report["toolchain"].items():
        digest = fingerprint(receipt, evidence.root / "build" / name)
        if runtime_dir is not None:
            checked_bytes(file_bytes(runtime_dir, name), digest, name)
    evidence.regression(report["regression"])
    if mode == "regression-only":
        return []

    panel = report["benchmark"]
    evidence.benchmark(panel, timed=mode == "timed")
    rows = []
    for block, batch in enumerate(panel["blocks"], 1):
        for position, sample in enumerate(batch["runs"], 1):
            n, arm = str(sample["n"]), sample["arm"]
            build = panel["builds"][arm]
            rows.append([
                sha, version, report["platform"], block, position, sample["n"], arm, sample["process_ms"],
                panel["summary"][n]["median_ms"][arm], *batch["load_before"], *batch["load_after"],
                panel["inputs"][n]["sha256"], sample["stdout"]["sha256"], sample["stderr"]["sha256"],
                build["binary"]["sha256"], build.get("native", {}).get("sha256"),
                build.get("hit_sites"), build.get("reuse_sites"),
                panel["probes"][n]["commits"] if arm == "hit" else None,
            ])
    return rows


def verify(path, output=None, *, source_root=ROOT, runtime_dir=None, revision=None, mode="timed"):
    """Return scored rows and optionally write a new CSV after full verification."""
    require(mode in ("timed", "verify-only", "regression-only"), "unknown capture mode")
    require(output is None or mode == "timed", "CSV requires a timed capture")
    options = (source_root, runtime_dir, revision, mode)
    if path.is_dir():
        directory = path.resolve()
        rows = capture_rows(lambda name: file_bytes(directory, name), *options)
    else:
        with ZipFile(path) as archive:
            rows = capture_rows(zip_reader(archive), *options)
    if output is not None:
        with output.open("x", encoding="utf-8", newline="") as stream:
            writer = csv.writer(stream, lineterminator="\n")
            writer.writerow(CSV_HEADER)
            writer.writerows(rows)
    return rows


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verify", required=True, type=Path, metavar="ZIP_OR_DIRECTORY")
    parser.add_argument("--csv", type=Path, metavar="NEW_CSV", help="export all 64 verified timed launches")
    parser.add_argument("--source-root", type=Path, default=ROOT,
                        help="trusted checkout containing the captured input sources (default: this checkout)")
    parser.add_argument("--runtime-dir", type=Path, help="rehash retained bender, bender.h and libbender.a")
    parser.add_argument("--revision", help="require this exact capture revision")
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--verify-only", action="store_const", dest="mode", const="verify-only")
    modes.add_argument("--regression-only", action="store_const", dest="mode", const="regression-only")
    parser.set_defaults(mode="timed")
    args = parser.parse_args(argv)
    try:
        rows = verify(args.verify, args.csv, source_root=args.source_root, runtime_dir=args.runtime_dir,
                      revision=args.revision, mode=args.mode)
    except (OSError, ValueError, RuntimeError, BadZipFile) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")
    print(f"Verified WPO table-hit capture ({args.mode}): {len(rows)} timed launches.")


if __name__ == "__main__":
    main()

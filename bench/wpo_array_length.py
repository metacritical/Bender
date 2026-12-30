"""AI-authored macOS arm64 array LEN and cyclic SSA call benchmark and verifier."""

import argparse
import csv
from dataclasses import dataclass
import io
import json
import math
import os
from pathlib import Path
import platform
import re
import shutil
import statistics
import subprocess

import wpo_array_length_loops as cyclic
from wpo_pair_count import (
    AOT_FLAGS, ARMS as PAIR_ARMS, CC_OPTIONS, INSTRUCTION, METAL, NO_TELEMETRY, ROOT, SYMBOL,
    chez, digest, git, orders as pair_orders, record_compiler, resolve_compiler,
)
from wpo_pair_report import (
    OBJDUMP, RUNTIME, SOURCES, fields, hash_value, matches, member, original_path, require,
    same_record, unique_object, validate_compiler,
)


ARMS = ("native", "wpo", "length", "c", "sbcl", "chez")
BENDER_ARMS = ARMS[:3]
LEAVES = ("plain-count", "scaled-count", "paired-count")
BATCH = "batch"
SOURCE = "bench/array-length"
N = 100_000
CHECKSUM = 31 * N + N * (N - 515) // 4  # Exact for this N (equally many even and odd i).
CALLS = 2 * N * len(LEAVES)
MIN_HITS = CALLS * 99 // 100
MARKER = "/* WPO guarded array length call */"
PROBE_FLAG = "-DBENDER_WPO_UNBOXED_PROBE"


@dataclass(frozen=True)
class Workload:
    variant: str
    leaves: tuple
    sources: tuple
    checksum: int
    loops: bool = False

    @property
    def arms(self):
        return ("native", "wpo", self.variant, "c", "sbcl", "chez")

    @property
    def bender_arms(self):
        return self.arms[:3]


HISTORICAL = Workload("length", LEAVES, SOURCES, CHECKSUM)
LOOPS = Workload("loop", cyclic.LEAVES, tuple(name.replace("control", "loops") for name in SOURCES),
                 cyclic.checksum(N), loops=True)


def orders(mode=HISTORICAL):
    rename = dict(zip(PAIR_ARMS, mode.arms))
    for order in pair_orders():
        yield tuple(rename[arm] for arm in order)


def parse(output, mode=HISTORICAL):
    match = re.fullmatch(rb"([0-9]+),((?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?)\n",
                         output)
    require(match and match[1] == str(mode.checksum).encode("ascii"), f"invalid timing output: {output!r}")
    elapsed = float(match[2])
    require(math.isfinite(elapsed) and elapsed > 0, f"invalid elapsed milliseconds: {output!r}")
    return elapsed


def length_hits(stderr, enabled=False):
    require(b"registration refused" not in stderr, "native registration refused")
    rows = [row for row in stderr.splitlines() if row.startswith(b"wpo-unboxed length")]
    if not enabled:
        require(not rows, f"unexpected array LEN probe output: {rows!r}")
        return 0
    require(len(rows) == 1, f"expected one array LEN probe row: {rows!r}")
    match = re.fullmatch(rb"wpo-unboxed length=([1-9][0-9]*)", rows[0])
    require(match, f"malformed array LEN probe row: {rows[0]!r}")
    hits = int(match[1])
    require(MIN_HITS <= hits <= CALLS, f"array LEN probe hits {hits}, expected {MIN_HITS}..{CALLS}")
    return hits


def generated_sites(code, manifest, enabled, mode=HISTORICAL):
    """Require the timed call sites to belong to the ordinary boxed batch executor."""
    ids = {}
    for line in manifest.splitlines():
        ident, _, name = line.partition(" ")
        if name in (*mode.leaves, BATCH):
            require(matches(ident, r"[0-9]+") and name not in ids and ident not in ids.values(),
                    f"invalid executor manifest entry: {line}")
            ids[name] = ident
    require(BATCH in ids, "missing boxed batch executor in manifest")
    symbol = f"nx_{ids[BATCH]}"
    _, start, body = code.partition(f"static BenderNativeStep {symbol}("
                                    "BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {")
    body, end, _ = body.partition(f"static const BenderNativeCode {symbol}_code =")
    require(start and end and "NX_BOUNDARY(" in body, "missing boxed batch executor body")
    require("bender_native_work_event(" not in code, "work-site telemetry in timed native C")
    mixed = re.findall(r"^NX_WPO_UNBOXED_NOINLINE static int nx_wpo_unboxed_(\d+)\("
                       r"[^\n]*const BenderArray \*[^\n]*\) \{$", code, re.M)
    if not enabled:
        markers = (MARKER, cyclic.LOOP_MARKER, cyclic.CFG_MARKER) if mode.loops else (MARKER,)
        require(not mixed and all(marker not in code for marker in markers),
                "array LEN emitted in a control")
        return ids[BATCH], {}, 0

    require(all(name in ids for name in mode.leaves), "missing length leaf descriptor")
    sites = {name: ids[name] for name in mode.leaves}
    expected = sorted(sites.values())
    pattern = r"\bif \(nx_wpo_unboxed_(\d+)\("
    batch = [re.search(pattern, part) for part in body.split(MARKER)[1:]]
    parts = code.split(MARKER)[1:]
    all_sites = [re.search(pattern, part) for part in parts]
    require(all(batch) and sorted(match[1] for match in batch) == expected,
            "boxed batch must have one guarded call to each length leaf")
    require(all(all_sites) and {match[1] for match in all_sites} == set(expected)
            and sorted(mixed) == expected, "unexpected generated length sites or bodies")
    if mode.loops:
        require(code.count(cyclic.CFG_MARKER) == code.count(cyclic.LOOP_MARKER) == len(parts)
                and all(cyclic.check_markers(part, match) for part, match in zip(parts, all_sites)),
                "expected CFG and loop markers on every guarded call")
    return ids[BATCH], sites, len(all_sites)


def linked_bodies(text, exe, batch, sites, mode=HISTORICAL):
    """Read instruction counts for the boxed caller and actual mixed-leaf symbols."""
    images = re.findall(r"^(.+):\s+file format mach-o arm64$", text, re.M)
    require(images in ([str(exe)], [exe.name]), f"{exe.name}: expected linked macOS arm64 image")
    heading = "Disassembly of section __TEXT,__text:\n"
    require(heading in text, f"{exe.name}: missing __TEXT,__text")
    main = "_main"
    symbols = {main, *(f"_nx_wpo_unboxed_{i}" for i in sites.values())}
    if batch is not None:
        symbols.add(f"_nx_{batch}")
    bodies = {}
    edges = {symbol: [] for symbol in symbols}
    current = None
    for line in text.split(heading, 1)[1].split("\nDisassembly of section ", 1)[0].splitlines():
        label = SYMBOL.fullmatch(line)
        if label:
            address, name = label.groups()
            current = None
            if mode.loops and batch is not None and name.startswith("_nx_wpo_unboxed_"):
                # Only the separately linked probe has the report destructor.
                report = exe.name.endswith("-probe") and name == "_nx_wpo_unboxed_report"
                require(name == "_nx_wpo_unboxed_ok" or report or name in symbols,
                        f"{exe.name}: unexpected linked mixed length body")
            if name in symbols:
                require(name not in bodies, f"{exe.name}: duplicate linked symbol {name}")
                current = bodies[name] = dict(symbol=name, address=address, instructions=0)
        elif current is not None and (instruction := INSTRUCTION.match(line)):
            expected = int(current["address"], 16) + 4 * current["instructions"]
            require(int(instruction[1], 16) == expected,
                    f"{exe.name}: noncontiguous instructions in {current['symbol']}")
            current["instructions"] += 1
            if mode.loops and (branch := cyclic.BRANCH.match(line)):
                edges[current["symbol"]].append((expected, branch[2], int(branch[3], 16)))
    require(bodies.keys() == symbols and all(body["instructions"] for body in bodies.values()),
            f"{exe.name}: missing linked batch or length leaf body")
    leaves = {name: bodies[f"_nx_wpo_unboxed_{ident}"] for name, ident in sites.items()}
    if mode.loops:
        cyclic.check_linked(exe, f"_nx_{batch}", leaves, edges)
    return leaves


def common_settings(root, out, mode=HISTORICAL):
    settings = dict(LC_ALL="C", TMPDIR=str(out), BENDER_TOOLS=str(root / "tools"),
                    BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_TIMESLICE="0",
                    BENDER_QUANTUM_REFILL="0", BENDER_EXECUTOR_LEAF_MIN_CALLS="0",
                    BENDER_NATIVE_EXECUTORS="1", BENDER_NATIVE_S1A="0", BENDER_NATIVE_S4="0",
                    BENDER_NATIVE_CONT_STATIC="0", BENDER_NATIVE_MAIN_REGION="0",
                    BENDER_NATIVE_PRIVATE_CALLS="0", BENDER_NATIVE_SCALAR_STRIPS="0",
                    BENDER_NATIVE_LOOP_STRIP="0", BENDER_NATIVE_LOOP_STRIPS="0",
                    BENDER_WPO_INCREMENTAL="0")
    if mode.loops:
        settings["XDG_CACHE_HOME"] = str(out / "run-cache")
    return settings


def build_command(root, out, arm, mode=HISTORICAL):
    length = arm == mode.variant or (mode.loops and arm == "wpo")
    settings = dict(BENDER_WPO_UNBOXED="0" if arm == "native" else "1",
                    BENDER_WPO_UNBOXED_LENGTH=str(int(length)),
                    XDG_CACHE_HOME=str(out / f"{arm}-cache"), CC=str(out / "record-cc"),
                    PAIR_COUNT_CC_TRACE=str(out / f"{arm}.compiler-argv"))
    if mode.loops:
        settings.update(BENDER_WPO_UNBOXED_LENGTH_CFG=str(int(length)),
                        BENDER_WPO_UNBOXED_LENGTH_LOOP=str(int(arm == mode.variant)))
    return dict(argv=list(map(str, [root / "build/bender", "build", root / SOURCE / mode.sources[0],
                                    "--no-jit", "--no-pgo", "--no-incremental",
                                    "--no-wpo" if arm == "native" else "--wpo", "-o", out / arm])),
                settings=settings)


def check_compile(trace, root, image, cc):
    # Explicit BENDER_NATIVE_EXECUTORS=1 suppresses the CLI capability probe.
    # Validate the single stock compile/link invocation through the recorder.
    require(trace.endswith(b"\0\0") and trace.count(b"\0\0") == 1,
            f"{image.name}: expected one compiler invocation")
    argv = trace[:-2].decode("utf-8").split("\0")
    prefix = [cc, *CC_OPTIONS, *AOT_FLAGS, NO_TELEMETRY]
    tags = argv[len(prefix):len(prefix) + 2]
    require(len(tags) == 2
            and all(matches(arg, rf'-D{tag}="[0-9a-f]{{1,12}}"')
                    for arg, tag in zip(tags, ("BENDER_AOT_SRC_HASH", "BENDER_AOT_PATH_TAG"))),
            f"{image.name}: missing AOT source/path tags")
    prefix.extend([*tags, "-I", str(root / "build"), "-I", str(root / "src/include"),
                   str(image.with_suffix(".c")), str(image.parent / f"{image.name}-native/native.c"),
                   str(root / "build/libbender.a"), *METAL])
    tail = ["-lm", "-lpthread", "-o", str(image)]
    require(argv in ([*prefix, *tail], [*prefix, "-framework", "IOSurface", *tail]),
            f"{image.name}: unexpected AOT compile or link arguments")
    return argv


def probe_command(argv, image):
    # Recompile the measured launcher's C and native.c, never regenerate them.
    cut = 1 + len(CC_OPTIONS)
    return [*argv[:cut], PROBE_FLAG, *argv[cut:-1], str(image)]


def c_command(root, out, cc, mode=HISTORICAL):
    return [cc, *CC_OPTIONS, "-std=c11", "-O3", "-ffp-contract=off", "-fno-fast-math",
            str(root / SOURCE / mode.sources[1]), "-o", str(out / "c")]


def launches(root, out, peers, mode=HISTORICAL):
    source = root / SOURCE
    return {"vm": [str(root / "build/bender"), "--no-jit", str(source / mode.sources[0])],
            **{name: [str(out / name)] for name in (*mode.bender_arms, "c")},
            "sbcl": [peers["sbcl"], "--noinform", "--no-userinit", "--no-sysinit",
                     "--script", str(source / mode.sources[2])],
            "chez": [peers["chez"], "--script", str(source / mode.sources[3])]}


def run_plan(root, out, peers, mode=HISTORICAL):
    args = launches(root, out, peers, mode)
    for arm, argv in args.items():
        yield f"check-{arm}", [*argv, "--check"]
    for arm in mode.bender_arms:
        yield f"probe-{arm}", [str(out / f"{arm}-probe"), str(N)]
    for arm, argv in args.items():
        yield f"warm-{arm}", [*argv, str(N)]
    for block, order in enumerate(orders(mode), 1):
        for arm in order:
            yield f"block-{block:02d}-{arm}", [*args[arm], str(N)]


def run_result(directory, name, stdout, stderr, mode=HISTORICAL):
    if name.startswith("check-"):
        require(stdout == b"ok\n", f"{name}: expected ok, got {stdout!r}")
    enabled = name == f"probe-{mode.variant}"
    hits = length_hits(stderr, enabled)
    if name.startswith("check-"):
        return None
    try:
        elapsed = parse(stdout, mode)
    except ValueError as error:
        raise ValueError(f"{directory}/{name}: {error}") from error
    return hits if name.startswith("probe-") else elapsed


def summarize(revision, values, mode=HISTORICAL):
    samples = []
    for block, order in enumerate(orders(mode), 1):
        samples.append(dict(revision=revision, block=block, iterations=N, checksum=mode.checksum,
                            order=" ".join(order),
                            **{arm + "_ms": values[f"block-{block:02d}-{arm}"] for arm in mode.arms}))
    return dict(samples=samples,
                probe_hits={arm: values[f"probe-{arm}"] for arm in mode.bender_arms},
                median_ms={arm: statistics.median(row[arm + "_ms"] for row in samples) for arm in mode.arms},
                wins={arm: sum(row[mode.variant + "_ms"] < row[arm + "_ms"] for row in samples)
                      for arm in mode.arms if arm != mode.variant})


def timing_csv(samples, mode=HISTORICAL):
    stream = io.StringIO(newline="")
    columns = ("revision", "block", "iterations", "checksum", "order", *(arm + "_ms" for arm in mode.arms))
    writer = csv.DictWriter(stream, fieldnames=columns, lineterminator="\n")
    writer.writeheader()
    writer.writerows(samples)
    return stream.getvalue().encode("utf-8")


def capture_files(plan, mode=HISTORICAL):
    yield "record-cc"
    yield from (f"sources/{name}" for name in mode.sources)
    for arm in mode.bender_arms:
        yield from (f"{arm}.c", f"{arm}-native/native.c", f"{arm}-native/native-executors.txt",
                    f"{arm}.log", f"{arm}.compiler-argv")
    for name in (*mode.bender_arms, *(f"{arm}-probe" for arm in mode.bender_arms), "c"):
        yield name
        yield f"{name}.disassembly"
    for name, _ in plan:
        yield f"runs/{name}.out"
        yield f"runs/{name}.err"
    yield "timings.csv"


def inspect_builds(directory, root, out, compiler, compile_argv, mode=HISTORICAL):
    result = {}
    conditions = None
    for arm in mode.bender_arms:
        argv = check_compile((directory / f"{arm}.compiler-argv").read_bytes(), root, out / arm, compiler)
        require(compile_argv[arm] == argv, f"{arm}: compiler argv disagrees with trace")
        probe = f"{arm}-probe"
        require(compile_argv[probe] == probe_command(argv, out / probe), f"{probe}: compile argv mismatch")
        start = argv.index(str(out / f"{arm}.c"))
        common = argv[:start] + argv[start + 2:-1]
        if conditions is None:
            conditions = common
        require(conditions == common, f"{arm}: AOT compile conditions differ")
        native = directory / f"{arm}-native"
        batch, sites, markers = generated_sites((native / "native.c").read_text(encoding="utf-8"),
                                                 (native / "native-executors.txt").read_text(encoding="utf-8"),
                                                  arm == mode.variant, mode)
        for name in (arm, probe):
            text = (directory / f"{name}.disassembly").read_text(encoding="utf-8")
            linked = linked_bodies(text, out / name, batch, sites, mode)
            result[name] = dict(batch=batch, markers=markers, linked_leaves=linked)
    require(compile_argv["c"] == c_command(root, out, compiler, mode), "c: compile argv mismatch")
    linked_bodies((directory / "c.disassembly").read_text(encoding="utf-8"), out / "c", None, {})
    return result


def verify(directory, mode=HISTORICAL):
    """Check the captured evidence without using the original checkout or executing binaries."""
    directory = directory.resolve()
    report = json.loads(member(directory, "results.json").read_text(encoding="utf-8"),
                        object_pairs_hook=unique_object)
    fields(report, ("revision", "version", "platform", "root", "out", "settings", "compiler",
                    "runtime", "peers", "build_commands", "compile_argv", "files", "run_commands",
                    "calls", "samples", "probe_hits", "median_ms", "wins", "linked"), "results.json")
    revision, version = report["revision"], report["version"]
    require(matches(revision, r"[0-9a-f]{40}") and isinstance(version, str)
            and matches(version.rsplit("-", 1)[-1], r"[0-9a-f]{4,40}")
            and revision.startswith(version.rsplit("-", 1)[-1]), "inconsistent revision/version")
    require(matches(report["platform"], r"(?:macOS|Darwin)-[^\r\n]*\barm64\b[^\r\n]*"),
            "expected a macOS arm64 capture")
    root, out = (original_path(report[key], key) for key in ("root", "out"))
    require(not out.is_relative_to(root), "capture must be external")
    require(report["settings"] == common_settings(root, out, mode), "unexpected benchmark settings")
    require(same_record(report["calls"], CALLS), "unexpected length call budget")
    fields(report["runtime"], RUNTIME, "runtime")
    for name, sha in report["runtime"].items():
        hash_value(sha, name)
    peers = report["peers"]
    fields(peers, ("sbcl", "chez"), "peers")
    for name, path in peers.items():
        original_path(path, name)
    plan = list(run_plan(root, out, peers, mode))
    files = report["files"]
    fields(files, capture_files(plan, mode), "capture files")
    for name, sha in files.items():
        hash_value(sha, name)
        require(digest(member(directory, name)) == sha, f"SHA-256 mismatch: {name}")
    cc = validate_compiler(directory, report["compiler"], None)
    require(report["build_commands"] == [build_command(root, out, arm, mode) for arm in mode.bender_arms],
            "unexpected Bender build commands")
    argv = report["compile_argv"]
    fields(argv, (*mode.bender_arms, *(f"{arm}-probe" for arm in mode.bender_arms), "c"), "compile_argv")
    linked = inspect_builds(directory, root, out, cc, argv, mode)
    require(same_record(report["linked"], linked), "linked body receipts disagree with disassembly or source")
    require(files[mode.variant] not in {files["native"], files["wpo"], files[f"{mode.variant}-probe"]},
            f"{mode.variant} image must differ from the controls and probe")
    require(report["run_commands"] == dict(plan), "unexpected run commands or schedule")
    values = {name: run_result(directory / "runs", name,
                               (directory / f"runs/{name}.out").read_bytes(),
                                (directory / f"runs/{name}.err").read_bytes(), mode) for name, _ in plan}
    summary = summarize(revision, values, mode)
    for key, expected in summary.items():
        require(same_record(report[key], expected), f"{key} disagrees with run receipts")
    require((directory / "timings.csv").read_bytes() == timing_csv(summary["samples"], mode),
            "timings.csv disagrees with run receipts")
    return report


def export_csv(report, destination, mode=HISTORICAL):
    with destination.open("x", encoding="utf-8", newline="") as stream:
        writer = csv.writer(stream, lineterminator="\n")
        writer.writerow(["revision", "version", "platform", "block", "position", "arm", "iterations",
                         "checksum", "elapsed_ms", "median_ms", f"{mode.variant}_wins_vs_arm", "probe_hits",
                         "binary_sha256", *(f"{name}_instructions" for name in mode.leaves)])
        for row in report["samples"]:
            for position, arm in enumerate(row["order"].split(), 1):
                bodies = report["linked"].get(arm, {}).get("linked_leaves", {})
                writer.writerow([report["revision"], report["version"], report["platform"], row["block"],
                                 position, arm, row["iterations"], row["checksum"], row[arm + "_ms"],
                                 report["median_ms"][arm], report["wins"].get(arm),
                                 report["probe_hits"].get(arm), report["files"].get(arm),
                                  *(bodies.get(name, {}).get("instructions", 0 if arm in mode.bender_arms else None)
                                    for name in mode.leaves)])


def measure(out, mode=HISTORICAL):
    revision = git("rev-parse", "HEAD")
    cli = ROOT / "build/bender"
    require(platform.system() == "Darwin" and platform.machine() == "arm64"
            and not git("status", "--porcelain") and not out.is_relative_to(ROOT) and not out.exists(),
            "use a clean macOS arm64 checkout and a fresh external directory")
    version = subprocess.check_output([cli, "-v"], text=True).strip()
    require(version.endswith("-" + git("log", "-1", "--format=%h")), "build does not match the checkout")
    env = {key: value for key, value in os.environ.items()
           if not key.startswith(("BENDER_", "JANET_", "WPO_"))
           and key not in ("CCC_OVERRIDE_OPTIONS", "CCC_ADD_ARGS")}
    cc = resolve_compiler(env.get("CC", "clang"))
    sbcl = shutil.which("sbcl")
    require(sbcl, "sbcl unavailable")
    peers = {"sbcl": str(Path(sbcl).absolute()), "chez": chez()}
    settings = common_settings(ROOT, out, mode)
    env.update(settings, CC=cc)
    out.mkdir(parents=True)
    (out / "sources").mkdir()
    (out / "runs").mkdir()
    wrapper = out / "record-cc"
    record_compiler(wrapper, cc)

    def run(argv, **overrides):
        process = subprocess.run(argv, cwd=out, env={**env, **overrides}, stdin=subprocess.DEVNULL,
                                 capture_output=True, timeout=180)
        if process.returncode:
            raise RuntimeError(f"{argv}: exit {process.returncode}\n"
                               f"{process.stdout[-1000:]!r}\n{process.stderr[-2000:]!r}")
        return process

    def disassemble(name):
        (out / f"{name}.disassembly").write_bytes(run([*OBJDUMP, str(out / name)]).stdout)

    compiler = dict(path=cc, sha256=digest(Path(cc)),
                    version=run([cc, *CC_OPTIONS, "--version"]).stdout.decode().strip(),
                    target=run([cc, *CC_OPTIONS, "-dumpmachine"]).stdout.decode().strip(),
                    recorder=dict(path=wrapper.name, sha256=digest(wrapper)))
    validate_compiler(out, compiler, None)
    runtime = {name: digest(ROOT / "build" / name) for name in RUNTIME}
    for name in mode.sources:
        shutil.copyfile(ROOT / SOURCE / name, out / "sources" / name)
    build_commands = [build_command(ROOT, out, arm, mode) for arm in mode.bender_arms]
    compile_argv = {}
    for arm, command in zip(mode.bender_arms, build_commands):
        result = run(command["argv"], **command["settings"])
        (out / f"{arm}.log").write_bytes(result.stdout + result.stderr)
        argv = check_compile((out / f"{arm}.compiler-argv").read_bytes(), ROOT, out / arm, cc)
        compile_argv[arm] = argv
        disassemble(arm)
        probe = f"{arm}-probe"
        compile_argv[probe] = probe_command(argv, out / probe)
        run(compile_argv[probe])
        disassemble(probe)
    compile_argv["c"] = c_command(ROOT, out, cc, mode)
    run(compile_argv["c"])
    disassemble("c")
    linked = inspect_builds(out, ROOT, out, cc, compile_argv, mode)

    plan = list(run_plan(ROOT, out, peers, mode))
    evidence = {name: digest(out / name) for name in capture_files([], mode) if name != "timings.csv"}
    values = {}
    for name, argv in plan:
        result = run(argv)
        (out / f"runs/{name}.out").write_bytes(result.stdout)
        (out / f"runs/{name}.err").write_bytes(result.stderr)
        values[name] = run_result(out / "runs", name, result.stdout, result.stderr, mode)
    require(all(digest(out / name) == sha for name, sha in evidence.items())
            and all(digest(ROOT / "build" / name) == sha for name, sha in runtime.items())
            and all(digest(ROOT / SOURCE / name) == evidence[f"sources/{name}"] for name in mode.sources)
            and digest(Path(cc)) == compiler["sha256"]
            and git("rev-parse", "HEAD") == revision and not git("status", "--porcelain"),
            "checkout, runtime, compiler or linked evidence changed during capture")
    summary = summarize(revision, values, mode)
    (out / "timings.csv").write_bytes(timing_csv(summary["samples"], mode))
    report = dict(revision=revision, version=version, root=str(ROOT), out=str(out),
                  platform=platform.platform(), settings=settings, compiler=compiler, runtime=runtime,
                  peers=peers, build_commands=build_commands, compile_argv=compile_argv,
                  files={name: digest(out / name) for name in capture_files(plan, mode)},
                  run_commands=dict(plan), linked=linked, calls=CALLS, **summary)
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return verify(out, mode)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    action = parser.add_mutually_exclusive_group(required=True)
    action.add_argument("--out", type=Path, help="measure into a fresh external directory")
    action.add_argument("--verify", type=Path, help="verify a retained capture offline")
    parser.add_argument("--csv", type=Path, help="export verified long-form CSV to a new file")
    parser.add_argument("--loops", action="store_true", help="measure or verify cyclic SSA array calls")
    args = parser.parse_args(argv)
    if args.csv is not None and args.verify is None:
        parser.error("--csv requires --verify")
    mode = LOOPS if args.loops else HISTORICAL
    try:
        report = measure(args.out.resolve(), mode) if args.out else verify(args.verify, mode)
        if args.csv is not None:
            export_csv(report, args.csv, mode)
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")
    print(json.dumps({key: report[key] for key in ("probe_hits", "median_ms", "wins")}, indent=2))


if __name__ == "__main__":
    main()

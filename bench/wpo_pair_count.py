"""AI-authored balanced comparison of three local pair uses on macOS arm64."""
import argparse
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import re
import shlex
import shutil
import statistics
import subprocess

from micro.panel.chez import executable as chez


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "bench/pair-count"
BUILD = ROOT / "build"
CLI = BUILD / "bender"
ARMS = ("native", "wpo", "count", "c", "sbcl", "chez")
RET = {"pair-count": (3, 2), "pair-observe": (5, 2), "pair-sum": (6, 4)}
N = 100_000
CHECKSUM = 3 * N * (N - 1) // 2 - 993 * N
CC_OPTIONS = ("--no-default-config",)
AOT_FLAGS = ("-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
             "-w", "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_AOT_TRAINED=1")
NO_TELEMETRY = "-DBENDER_NATIVE_TELEMETRY=0"
METAL = ("-framework", "Metal", "-framework", "Foundation", "-framework",
         "MetalPerformanceShaders", "-framework", "MetalPerformanceShadersGraph")
SYMBOL = re.compile(r"^([0-9a-f]+) <([^>]+)>:$")
INSTRUCTION = re.compile(r"^\s*([0-9a-f]+):\s+\S")


def orders():
    # Balance both launch position and adjacent competitors.
    for start in range(6):
        row = tuple(ARMS[(start + step) % 6] for step in (0, 1, -1, 2, -2, 3))
        yield row
        yield row[::-1]


def parse(output):
    fields = output.decode("ascii").strip().split(",")
    if len(fields) != 2 or int(fields[0]) != CHECKSUM:
        raise ValueError(output)
    ms = float(fields[1])
    if not math.isfinite(ms) or ms <= 0:
        raise ValueError(output)
    return ms


def check_counts(log):
    counts = {}
    for line in log.decode().splitlines():
        if not line.startswith("pair-count-census "):
            continue
        _, name, *fields = line.split()
        hits, misses, shared_hits, shared_misses, ops, *pcs = map(int, fields)
        if name not in RET or shared_hits or shared_misses:
            raise ValueError(line)
        end = RET[name][0]
        # Each function runs once in each iteration, in both batches.
        if (name in counts or hits != 2 * N or misses or ops != hits * end
                or pcs != [hits] * end + [0]):
            raise ValueError(line)
        counts[name] = dict(hits=hits, misses=misses, ops=ops, retired=pcs)
    if counts.keys() != RET.keys():
        raise ValueError(counts)
    return counts


def compare_bodies(timed, probe):
    """Only the probe's work-event calls may vary inside the machine entry path."""
    if "bender_native_work_event(" in timed:
        raise ValueError("work-event calls in timed code")
    plain = re.sub(r"bender_native_work_event\(d,\w+,BENDER_WORK_\w+\); ", "", probe)
    if plain != timed or plain == probe:
        raise ValueError("instrumented and timed bodies differ outside the work events")


def resolve_compiler(request):
    # The AOT driver accepts one executable path in CC, not a shell command.
    found = shutil.which(request)
    if not found or os.path.isdir(found):
        raise ValueError(f"CC must name one Clang executable: {request!r}")
    return str(Path(found).absolute())


def record_compiler(path, cc):
    # Capture each complete argv before calling the same compiler as the C
    # control and census. An empty final field separates the invocations.
    prefix = shlex.join([cc, *CC_OPTIONS])
    path.write_text(f"""#!/bin/sh
set -eu
printf '%s\\0' {prefix} "$@" '' >> "$PAIR_COUNT_CC_TRACE"
exec {prefix} "$@"
""")
    path.chmod(0o700)


def check_aot_compile(trace, cc, exe, telemetry):
    """Confirm the stock non-PGO, non-incremental macOS AOT compile and link."""
    generated = exe.with_name(exe.name + "-native")
    includes = ("-I", str(BUILD), "-I", str(ROOT / "src/include"))
    probe = (cc, *CC_OPTIONS, "-E", "-P", *includes, str(generated / "native-capability-probe.c"))
    fields = os.fsdecode(trace).split("\0\0")
    if len(fields) != 3 or fields[2] or tuple(fields[0].split("\0")) != probe:
        raise ValueError(f"{exe.name}: unexpected AOT compiler invocations")
    argv = fields[1].split("\0")
    prefix = [cc, *CC_OPTIONS, *AOT_FLAGS]
    if not telemetry:
        prefix.append(NO_TELEMETRY)
    index = len(prefix)
    tags = argv[index:index + 2]
    if (argv[:index] != prefix or len(tags) != 2
            or any(not re.fullmatch(rf'-D{tag}="[0-9a-f]{{1,12}}"', arg)
                   for tag, arg in zip(("BENDER_AOT_SRC_HASH", "BENDER_AOT_PATH_TAG"), tags))):
        raise ValueError(f"{exe.name}: unexpected AOT compile flags")
    prefix += [*tags, *includes, str(exe.with_suffix(".c")), str(generated / "native.c"),
               str(BUILD / "libbender.a"), *METAL]
    tail = ("-lm", "-lpthread", "-o", str(exe))
    if argv not in ([*prefix, *tail], [*prefix, "-framework", "IOSurface", *tail]):
        raise ValueError(f"{exe.name}: unexpected AOT compile inputs or link flags")
    return argv


def linked_bodies(disassembly, sites):
    """Index actual Mach-O text symbols and count their static instructions."""
    if not re.search(r":\s+file format mach-o arm64$", disassembly, re.M):
        raise ValueError("expected a linked macOS arm64 disassembly")
    header = "Disassembly of section __TEXT,__text:\n"
    if header not in disassembly:
        raise ValueError("missing __TEXT,__text disassembly")
    text = disassembly.split(header, 1)[1].split("\nDisassembly of section ", 1)[0]
    bodies = {}
    current = None
    for line in text.splitlines():
        label = SYMBOL.fullmatch(line)
        if label:
            address, name = label.groups()
            current = None
            if not name.startswith("_nx_pair_count_") and name != "_main":
                continue
            if name in bodies:
                raise ValueError(f"duplicate linked symbol: {name}")
            current = bodies[name] = dict(symbol=name, address=address, instructions=0)
        elif current is not None:
            instruction = INSTRUCTION.match(line)
            if instruction:
                if (int(instruction[1], 16)
                        != int(current["address"], 16) + 4 * current["instructions"]):
                    raise ValueError(f"noncontiguous linked instructions: {current['symbol']}")
                current["instructions"] += 1
    main = bodies.pop("_main", None)
    expected = {f"_nx_pair_count_{ident}" for ident in sites.values()}
    if not main or not main["instructions"] or bodies.keys() != expected:
        raise ValueError(f"linked pair-count symbols: expected {sorted(expected)}, found {sorted(bodies)}")
    if any(not body["instructions"] for body in bodies.values()):
        raise ValueError("missing linked pair-count instructions")
    return {name: bodies[f"_nx_pair_count_{ident}"] for name, ident in sites.items()}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT, text=True).strip()


def run_comparison(out, revision, version):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    # Clang's driver can inject or rewrite otherwise validated command options.
    for key in ("CCC_OVERRIDE_OPTIONS", "CCC_ADD_ARGS"):
        env.pop(key, None)
    cc = resolve_compiler(env.get("CC", "clang"))
    env.update(BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_TIMESLICE="0",
               BENDER_QUANTUM_REFILL="0", BENDER_EXECUTOR_LEAF_MIN_CALLS="0",
               BENDER_TOOLS=str(ROOT / "tools"), BENDER_SHARED_STACKS="0", LC_ALL="C", CC=cc)
    commands = []
    artifacts = {}

    def run(args, **settings):
        commands.append(dict(argv=list(map(str, args)), settings=settings))
        p = subprocess.run(args, cwd=out, env={**env, **settings}, stdin=subprocess.DEVNULL,
                           capture_output=True, timeout=180)
        if p.returncode:
            raise RuntimeError((args, p.stdout[-1000:], p.stderr[-2000:]))
        return p

    def remember(path):
        artifacts[path] = digest(path)
        return artifacts[path]

    def evidence(path):
        return dict(path=path.name, sha256=remember(path))

    def inspect(exe, sites):
        binary = remember(exe)
        asm = out / f"{exe.name}.disassembly"
        asm.write_bytes(run(["/usr/bin/objdump", "-d", "--disassemble-zeroes", "--no-show-raw-insn",
                             "--section=__text", exe]).stdout)
        return dict(binary=binary, disassembly=evidence(asm), linked_pairs=linked_bodies(asm.read_text(), sites))

    compiler_version = run([cc, *CC_OPTIONS, "--version"]).stdout.decode().strip()
    compiler_target = run([cc, *CC_OPTIONS, "-dumpmachine"]).stdout.decode().strip()
    if (not re.search(r"^.*\bclang version ", compiler_version)
            or not re.match(r"(?:arm64|aarch64)-apple-(?:darwin|macos)", compiler_target)):
        raise ValueError(f"CC must target macOS arm64 with Clang: {cc} ({compiler_target})")
    wrapper = out / "record-cc"
    record_compiler(wrapper, cc)
    runtime = {f: digest(BUILD / f) for f in ("bender", "libbender.a", "bender.h")}
    sources = {f.name: digest(f) for f in SOURCE.glob("control.*")}
    report = dict(revision=revision, version=version, runtime=runtime, sources=sources,
                  calls_per_function=N, checksum=CHECKSUM, settings={k: v for k, v in env.items()
                                                                    if k.startswith("BENDER_")},
                  compiler=dict(path=cc, sha256=remember(Path(cc)), version=compiler_version,
                                target=compiler_target, recorder=evidence(wrapper)),
                  commands=commands, builds={}, platform=platform.platform())
    source = SOURCE / "control.ben"
    matched_compile = None
    for arm in (*ARMS[:3], "probe"):
        active = arm in ("count", "probe")
        exe = out / arm
        trace = out / f"{arm}.compiler-argv"
        opts = dict(BENDER_WPO_PAIR_COUNT=str(int(active)), BENDER_WPO_AOT_MACHINE="1",
                    BENDER_WPO_SITES=str(int(arm == "probe")), XDG_CACHE_HOME=str(out / (arm + "-cache")),
                    CC=str(wrapper), PAIR_COUNT_CC_TRACE=str(trace))
        built = run([CLI, "build", source, "--no-jit", "--no-pgo", "--no-incremental",
                      "--no-wpo" if arm == "native" else "--wpo", "-o", exe], **opts)
        log = built.stdout + built.stderr
        build_log = out / f"{arm}.log"
        build_log.write_bytes(log)
        argv = check_aot_compile(trace.read_bytes(), cc, exe, telemetry=arm == "probe")
        plans = re.findall(r"^wpo-machine-pair-count (\d+) (\S+) return=(\d+) length=(\d+)$",
                           log.decode(), re.M)
        ids = {name: ident for ident, name, _, _ in plans}
        generated = out / f"{arm}-native"
        code = generated / "native.c"
        text = code.read_text()
        bodies = re.findall(r"^#define NX_PAIR_COUNT_FRAME_(\d+) 1$", text, re.M)
        definitions = re.findall(r"^static __attribute__\(\(noinline\)\) int nx_pair_count_(\d+)\(", text, re.M)
        if ({name: (int(pc), int(length)) for _, name, pc, length in plans} != (RET if active else {})
                or len(plans) != len(ids) or len(ids) != len(set(ids.values()))
                or sorted(bodies) != sorted(ids.values()) or sorted(definitions) != sorted(bodies)):
            raise ValueError((arm, plans, bodies, definitions))
        if arm != "probe" and "bender_native_work_event(" in text:
            raise ValueError(f"{arm}: work-event calls in timed code")
        inputs = argv.index(str(exe.with_suffix(".c")))
        common = [arg for arg in argv[:inputs] if arg != NO_TELEMETRY] + argv[inputs + 2:-1]
        if matched_compile is None:
            matched_compile = common
        elif common != matched_compile:
            raise ValueError(f"{arm}: AOT compiler conditions differ across arms")
        report["builds"][arm] = dict(**inspect(exe, ids), native=remember(code), sites=ids,
                                     launcher=remember(exe.with_suffix(".c")), log=evidence(build_log),
                                     compiler_trace=evidence(trace), compile_argv=argv)
        if arm != "probe":
            continue
        if ids != report["builds"]["count"]["sites"]:
            raise ValueError("probe and timed sites differ")
        compare_bodies((out / "count-native/native.c").read_text(), text)
        tags = [f"-D{prefix}_TAG=nx_{ids[name]}" for name, prefix in
                zip(RET, ("COUNT", "OBSERVE", "SUM"))]
        census = out / "census"
        witness_source = ROOT / "test/c/wpo-pair-count-census.c"
        # Use the timed count arm's bytecode image and the equivalent probe
        # native C (included by the witness), with the validated probe flags.
        census_argv = [*argv[:inputs], "-UNDEBUG", "-I", str(generated), *tags,
                       str(out / "count.c"), str(witness_source), *argv[inputs + 2:-1], str(census)]
        run(census_argv)
        report["probe"] = dict(**inspect(census, ids), compile_argv=census_argv, source=remember(witness_source))
    run([cc, *CC_OPTIONS, "-std=c11", "-O3", "-ffp-contract=off", "-fno-fast-math",
          SOURCE / "control.c", "-o", out / "c"])
    report["builds"]["c"] = inspect(out / "c", {})
    parse(run([CLI, "--no-jit", source, str(N)]).stdout)
    witness = run([census, str(N)])
    census_log = out / "census.log"
    census_log.write_bytes(witness.stderr)
    parse(witness.stdout)
    report["probe"].update(counts=check_counts(witness.stderr), log=evidence(census_log))
    launch = {arm: [out / arm, str(N)] for arm in ARMS[:4]}
    launch.update(sbcl=["sbcl", "--noinform", "--no-userinit", "--no-sysinit",
                        "--script", SOURCE / "control.lisp", str(N)],
                  chez=[chez(), "--script", SOURCE / "control.ss", str(N)])
    for args in launch.values():
        parse(run(args).stdout)
    samples = []
    for block, order in enumerate(orders(), 1):
        times = {arm: parse(run(launch[arm]).stdout) for arm in order}
        samples.append(dict(revision=revision, block=block, iterations=N, checksum=CHECKSUM,
                            order=" ".join(order), **{arm + "_ms": times[arm] for arm in ARMS}))
    if (any(digest(BUILD / f) != h for f, h in runtime.items())
            or any(digest(SOURCE / f) != h for f, h in sources.items())
            or any(digest(path) != h for path, h in artifacts.items())
            or git("status", "--porcelain") or git("rev-parse", "HEAD") != revision):
        raise ValueError("checkout, compiler, source, runtime or build evidence changed during measurement")
    report["median_ms"] = {arm: statistics.median(r[arm + "_ms"] for r in samples) for arm in ARMS}
    report["wins"] = {arm: sum(r["count_ms"] < r[arm + "_ms"] for r in samples)
                      for arm in ARMS if arm != "count"}
    report["samples"] = samples
    with (out / "timings.csv").open("x", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(samples[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(samples)
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")
    print(report["probe"]["counts"], report["median_ms"], report["wins"], sep="\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    target = parser.parse_args().out.resolve()
    sha = git("rev-parse", "HEAD")
    compiler = subprocess.check_output([CLI, "-v"], text=True).strip()
    if (platform.system() != "Darwin" or platform.machine() != "arm64" or git("status", "--porcelain")
            or not compiler.endswith("-" + git("log", "-1", "--format=%h"))
            or ROOT in target.parents or target.exists()):
        parser.error("use a matching clean macOS arm64 build and a fresh external directory")
    target.mkdir(parents=True)
    run_comparison(target, sha, compiler)

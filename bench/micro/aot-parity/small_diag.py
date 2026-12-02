"""AI-authored unscored matrix-statistics attribution and tiled-kernel diagnostic."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shlex
import statistics
import subprocess

from small import HERE, REPO, build_module, replace_once, transform
from small_check import ROW_OFFSETS, SUITE, compare, helpers, instrument, records

PRODUCTS = 21_000_000
WITNESS_PRODUCTS = 27 + 8 + 1 + 16 + 64
ARMS = {
    "original": "",
    "tile-scalar": "-DSMALL_MATRIX_TILE",
    "tile-simd": "-DSMALL_MATRIX_TILE -DSMALL_MATRIX_SIMD",
    "sensitivity-NO-METER": "-DSMALL_MATRIX_TILE -DSMALL_MATRIX_SIMD -DSMALL_MATRIX_NOMETER",
}
METRICS = (
    "calls", "products", "charged", "room_checks", "denied", "reservations",
    "max_call", "max_reservation", "instrumented_c_ns",
)

# The prior witnesses use sides <4; exercise the actual packed FP path too.
TILED_WITNESS = """\
(matrix-witness "tile.round-order"
  [-1.0 (+ 1.0 step) (neg-zero) 0.0
   1e16 1.0 -1e16 0.0
   1e16 -1e16 1.0 0.0
   (neg-zero) 0.0 (neg-zero) (neg-zero)]
  [1.0 1.0 1.0 1.0
   (- 1.0 step) 1.0 1.0 1.0
   1.0 1.0 1.0 1.0
   1.0 1.0 1.0 1.0]
  4 0.0)
"""


def exact_source(source):
    return replace_once(instrument(source), r"^\(file/close matrix-output\)$",
                        TILED_WITNESS + "(file/close matrix-output)")


def spawn(cmd, *, env=None, cwd=REPO):
    p = subprocess.run(cmd, text=True, capture_output=True, env=env, cwd=cwd, timeout=180)
    if p.returncode:
        raise RuntimeError(f"{shlex.join(map(str, cmd))}: exit {p.returncode}\n{p.stdout}{p.stderr}")
    return p.stdout


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def cflags(cc):
    version = spawn([*shlex.split(cc), "--version"])
    return version, ("-fno-vectorize -fno-slp-vectorize" if "clang" in version.lower()
                     else "-fno-tree-vectorize")


def emit(cc, target, flags):
    spawn([*shlex.split(cc), "-O3", "-std=c99", "-S", "-fno-fast-math", "-ffp-contract=off",
           "-Isrc/include", "-Isrc/conf", "-Isrc/core", *shlex.split(flags),
           HERE / "small.c", "-o", target])
    asm = target.read_text().lower()
    arch = platform.machine().lower()
    if arch in ("aarch64", "arm64"):
        mul = r"\bfmul(?:\.2d|\s+v\d+\.2d)"
        add = r"\bfadd(?:\.2d|\s+v\d+\.2d)"
        fused = r"\bf(?:n?madd|n?msub|mla|mls)(?:[.\s])"
    elif arch in ("amd64", "x86_64"):
        mul, add, fused = r"\bv?mulpd\b", r"\bv?addpd\b", r"\bv?fn?m(?:add|sub)\w*\b"
    else:
        raise ValueError(f"no packed FP emit check for {arch}")
    packed = (len(re.findall(mul, asm)), len(re.findall(add, asm)))
    is_simd = "SMALL_MATRIX_SIMD" in flags
    if re.search(fused, asm) or not (all(packed) if is_simd else not any(packed)):
        raise ValueError(f"{target}: packed mul/add={packed}, unexpected code emission")
    return dict(packed_mul=packed[0], packed_add=packed[1], fused=0, sha256=sha(target))


def phase_source(source):
    # Preserve the exact RNG/pack and product text from the row-offset port.
    start = source.index("(defn randmatstat ")
    prep_start = source.index("\n    (def a (fill-randn!", start)
    prod_start = source.index("\n    (put v it ", prep_start)
    finish = source.index("\n  (/ (sample-std v) (mean v)))", prod_start)
    stop = finish + len("\n  (/ (sample-std v) (mean v)))")
    prep = source[prep_start:prod_start]
    prod = source[prod_start:finish]
    result = "\n  [(/ (sample-std v) (mean v)) v w])"
    return source[:finish] + result + source[stop:] + """
(defn diag-prepare [t]
  (def rng (math/rng 1776))
  (def st (randn-state))
  (def blocks (array/new-filled t nil))
  (for it 0 t""" + prep + """
    (put blocks it [P Q]))
  blocks)

(defn diag-replay [blocks]
  (def t (length blocks))
  (def v (array/new-filled t 0.0))
  (def w (array/new-filled t 0.0))
  (for it 0 t
    (def [P Q] (blocks it))""" + prod + result + "\n\n" + (HERE / "small-diag.ben").read_text()


def metrics(stdout):
    return dict(zip(METRICS, map(int, line(stdout, "metrics").split(",")), strict=True))


def line(stdout, tag):
    matches = [s.removeprefix(tag + ",") for s in stdout.splitlines() if s.startswith(tag + ",")]
    if len(matches) != 1:
        raise ValueError(f"expected one {tag} record, got {stdout!r}")
    return matches[0]


def aot(script, output, bender, cc, env, wanted):
    runtime = bender.parent.parent
    if not (runtime / "build/libbender.a").is_file() or not (runtime / "build/bender.h").is_file():
        raise ValueError("--native-aot needs build/bender, build/bender.h and libbender.a together")
    build_env = {**env, "BENDER_TOOLS": str(runtime / "tools")}
    log = spawn([bender, "--aot", script, "--native", "--no-auto-pgo", "-c", "-o", output],
                env=build_env, cwd=runtime)
    native = output.with_name(output.name + "-native") / "native.c"
    image = output.with_suffix(".c")
    manifest = native.with_name("native-executors.txt").read_text()
    executors = {name: int(id_) for id_, name in (line.split(" ", 1) for line in manifest.splitlines())}
    if not set(wanted).issubset(executors):
        raise ValueError(f"{script}: native executor(s) not emitted: {set(wanted) - executors.keys()}")
    spawn([*shlex.split(cc), "-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math",
           "-ffp-contract=off", "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_NO_PGO", "-rdynamic",
           "-Ibuild", "-Isrc/include", image, native, "build/libbender.a", "-lm", "-lpthread",
           "-o", output], env=build_env, cwd=runtime)
    output.with_suffix(".emit.log").write_text(log)
    return [output], {name: executors[name] for name in wanted}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("output", type=Path, help="new output directory")
    ap.add_argument("--bender", type=Path, default=REPO / "build/bender")
    ap.add_argument("--cc", default=os.getenv("CC", "cc"))
    ap.add_argument("--native-aot", action="store_true", help="emit/link and verify native AOT drivers")
    ap.add_argument("--timing-confirm-idle", action="store_true",
                    help="opt in to unscored samples only when no other timing panel is active")
    ap.add_argument("--samples", type=int, default=5)
    ap.add_argument("--clock-breakdown", action="store_true",
                    help="add separately instrumented inclusive C-call clocks (perturbs timing)")
    ap.add_argument("--sensitivity-no-meter", action="store_true",
                    help="never scored: omit native poll charges for an explicit sensitivity control")
    opts = ap.parse_args()
    if opts.samples < 1:
        ap.error("--samples must be positive")
    if opts.clock_breakdown and not opts.timing_confirm_idle:
        ap.error("--clock-breakdown requires --timing-confirm-idle")
    root, bender = opts.output.resolve(), opts.bender.resolve()
    root.mkdir()
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_TIMESLICE="1", BENDER_NO_PROFILE="1", BENDER_NATIVE_EXECUTORS="1",
               BENDER_NATIVE_SCALAR_STRIPS="1", BENDER_NATIVE_TVEC="1",
               XDG_CACHE_HOME=str(root / "cache"))
    version, disable_auto = cflags(opts.cc)
    arms = list(ARMS) if opts.sensitivity_no_meter else list(ARMS)[:-1]
    source = spawn(["patch", "-s", "-f", "-F", "0", "-o", "-", SUITE, ROW_OFFSETS])
    baseline = helpers(source)
    candidate = helpers(transform(source))
    files = {name: root / f"{name}.ben" for name in ("reference", "exact", "fair", "phases")}
    files["reference"].write_text(exact_source(baseline))
    files["exact"].write_text(exact_source(candidate) + """
(def stats (get-in small-matrix-env ['diagnostics :value]))
(printf "metrics,%s" (string/join (map string (stats false)) ","))
""")
    fair = (HERE / "small-fair.ben").read_text()
    fair = replace_once(fair, r"^\(def task ", """\
(def before-tasks (get-in (proc/lanes-stats) [:lanes 0 :tasks-run]))
(def task """)
    fair = replace_once(fair, r"^\(def \[status target\] \(ev/take supervisor\)\)$", """\
(def [status target] (ev/take supervisor))
(def requeues (- (get-in (proc/lanes-stats) [:lanes 0 :tasks-run]) before-tasks))
(assert (> requeues 30) "expected genuine scheduler resumes, not just a cooperative yield")
(printf "scheduler-resumes,%d" requeues)""")
    files["fair"].write_text((HERE / "small.ben").read_text() + "\n" + fair)
    files["phases"].write_text(phase_source(candidate))
    commands = {name: [bender, path] for name, path in files.items()}
    aot_executors = {}
    if opts.native_aot:
        for name in ("exact", "phases", "fair"):
            wanted = ["matmul!"] if name == "fair" else ["matmul!", "gram!", "randmatstat"]
            if name == "phases":
                wanted += ["diag-prepare", "diag-replay"]
            commands[name], aot_executors[name] = aot(
                files[name], root / f"{name}-aot", bender, opts.cc, env, wanted
            )
    reference = root / "reference.bin"
    spawn(commands["reference"], env={**env, "BENDER_SMALL_MATRIX_TRACE": str(reference)})
    expected = list(records(reference))
    traces = dict(expected)
    expected_result = traces["stats.return"] + traces["stats.v"] + traces["stats.w"]
    expected_inputs = b"".join(bits for key, bits in expected if key in ("trial.P", "trial.Q"))
    assert len(expected) == 14_020 and len(expected_inputs) == 1_600_000 and len(expected_result) == 16_008
    report = dict(unscored=True, native_aot=opts.native_aot, compiler=version,
                  bender_sha256=sha(bender), reference_sha256=sha(reference),
                  driver_sha256={name: sha(path) for name, path in files.items()}, arms={})
    if opts.native_aot:
        report["runtime_archive_sha256"] = sha(bender.parent / "libbender.a")
        report["aot_driver_sha256"] = {name: sha(commands[name][0]) for name in aot_executors}
        report["aot_executor_ids"] = aot_executors
    plain_modules = {}
    clock_modules = {}
    for arm in arms:
        flags = ARMS[arm]
        if "tile" in arm or arm.startswith("sensitivity"):
            flags += " " + disable_auto
        proof = root / f"{arm}-probe.so"
        library = plain_modules[arm] = root / f"{arm}.so"
        build_module(proof, opts.cc, flags + " -DSMALL_MATRIX_PROBE")
        build_module(library, opts.cc, flags)
        emission = None if arm == "original" else emit(opts.cc, root / f"{arm}.s", flags)
        data, prefix = root / f"{arm}.bin", root / f"{arm}-phases"
        settings = {**env, "BENDER_SMALL_MATRIX_MODULE": str(proof),
                    "BENDER_SMALL_MATRIX_CANDIDATE": "1", "BENDER_SMALL_MATRIX_TRACE": str(data)}
        work = metrics(spawn(commands["exact"], env=settings))
        compare(reference, data)
        if work["products"] != PRODUCTS + WITNESS_PRODUCTS:
            raise ValueError(f"{arm}: wrong product count including exactness witnesses: {work}")
        assert work["charged"] == (0 if arm.startswith("sensitivity") else work["products"])
        assert work["max_call"] == 128 and work["max_reservation"] == 20
        assert work["instrumented_c_ns"] == 0
        settings["BENDER_SMALL_MATRIX_MODULE"] = str(library)
        resumes = None
        if not arm.startswith("sensitivity"):
            resumes = int(line(spawn(commands["fair"], env=settings), "scheduler-resumes"))
        phase_env = {**settings, "BENDER_SMALL_DIAG_PROOF": str(prefix)}
        if opts.native_aot:
            phase_ids = aot_executors["phases"]
            phase_env["BENDER_SMALL_DIAG_NATIVE_IDS"] = ",".join(map(str, phase_ids.values()))
        stdout = spawn(commands["phases"], env=phase_env)
        assert prefix.with_suffix(".traces").read_bytes() == expected_result
        assert prefix.with_suffix(".inputs").read_bytes() == expected_inputs
        report["arms"][arm] = dict(cflags=flags, module_sha256=sha(library), emit=emission,
                                   counters=work, scheduler_witness_resumes=resumes)
        if opts.native_aot:
            entries = {int(id_): int(n) for tag, id_, n in
                       (s.split(",") for s in stdout.splitlines() if s.startswith("executor,"))}
            report["arms"][arm]["phase_executor_entries"] = {
                name: entries[id_] for name, id_ in phase_ids.items()
            }
        if opts.clock_breakdown:
            clock_modules[arm] = root / f"{arm}-clock.so"
            build_module(clock_modules[arm], opts.cc, flags +
                         " -D_POSIX_C_SOURCE=200809L -DSMALL_MATRIX_PROBE -DSMALL_MATRIX_CLOCK")
            report["arms"][arm]["clock_module_sha256"] = sha(clock_modules[arm])
    assert report["arms"]["tile-scalar"]["counters"] == report["arms"]["tile-simd"]["counters"]
    print(f"exact traces, all operands, emit checks, charging and genuine scheduler resumes: {root}")
    if opts.timing_confirm_idle:
        report["samples"] = sample(opts.samples, commands["phases"], env, plain_modules, clock_modules)
    (root / "unscored.json").write_text(json.dumps(report, indent=2) + "\n")


def sample(repeats, runner, env, plain_modules, clock_modules):
    # Clocked C instrumentation never mixed into the principal diagnostic
    # comparisons; no-meter remains separately and explicitly labelled.
    cases = [(arm, phase, path) for arm, path in plain_modules.items()
             for phase in ("full", "replay") + (("prep",) if arm == "original" else ())]
    cases += [(arm + "-CLOCK-INSTRUMENTED", "full", path) for arm, path in clock_modules.items()]
    rows = {f"{arm}/{phase}": [] for arm, phase, _ in cases}
    for i in range(repeats):
        off = i % len(cases)
        for arm, phase, path in cases[off:] + cases[:off]:
            stdout = spawn(runner, env={**env, "BENDER_SMALL_MATRIX_MODULE": str(path),
                                         "BENDER_SMALL_DIAG_PHASE": phase})
            seconds, tasks, polls, minors = line(stdout, "sample").split(",")
            row = dict(ms=float(seconds) * 1000, tasks=int(tasks), event_polls=int(polls), minors=int(minors))
            if arm.endswith("-CLOCK-INSTRUMENTED"):
                row["metrics"] = metrics(stdout)
                row["inclusive_c_ms"] = row["metrics"]["instrumented_c_ns"] / 1_000_000
                row["outside_c_ms"] = row["ms"] - row["inclusive_c_ms"]
            rows[f"{arm}/{phase}"].append(row)
    return {key: dict(median_ms=statistics.median(row["ms"] for row in value), runs=value)
            for key, value in rows.items()}


if __name__ == "__main__":
    main()

"""AI-authored balanced whole-process controls for the Stage 1 storage passes."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import statistics
import subprocess
import time

from benchmarksgame.game_fasta_reference import write_verified_stdin
from wpo_spec_layout import C_FLAGS, FORCED, GAME, ROOT, SIZES, checked_output, typed_source
import wpo_array_reuse_entry as entry
import wpo_array_transfer as transfer


SWITCHES = {"fannkuch": "S32_FLOW", "nbody": "F64_FLOW", "k-nucleotide": "TABLE_REUSE"}
CLI = ROOT / "build/bender"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def measure(work, name, verify, indices=False, reuse=False, induction=False, nested=False, shadow=False,
            array_induction=False, array_reuse=False, array_reuse_entry=False):
    if array_reuse_entry and (name != "nbody" or any(
            (indices, reuse, induction, nested, shadow, array_induction, array_reuse))):
        raise ValueError("entry guard qualification requires canonical N-body and a separate mode")
    work.mkdir()
    table = name == "k-nucleotide"
    small, large = (1000, 400000) if table else SIZES[name]
    original = GAME / f"{name}.ben"
    canonical = table or array_induction or array_reuse or array_reuse_entry
    controlled = original if canonical else work / "typed.ben"
    nested = nested or shadow
    switch = "BENDER_WPO_" + ("ARRAY_REUSE" if array_reuse else
                              "ARRAY_INDUCTION" if array_induction else "NESTED_SHADOW" if shadow else
                              "VECTOR_INDEX" if indices else "VECTOR_REUSE" if reuse else
                              "NESTED_INDUCTION" if nested else "INDUCTION" if induction else SWITCHES[name])
    if table:
        write_verified_stdin(work / "input.fa")
    elif not canonical:
        controlled.write_text(typed_source(name, original.read_text(), hinted=False))
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(LC_ALL="C", BENDER_NO_PROFILE="1", BENDER_PATH=str(ROOT / "lib"),
               BENDER_TOOLS=str(ROOT / "tools"), BENDER_JIT="off", BENDER_NUM_THREADS="1",
               XDG_CACHE_HOME=str(work / "cache"))
    inputs = {small: GAME / "expected/input.1000.fa", large: work / "input.fa"}
    expected = {small: GAME / "expected" / ("knucleotide.1000.out" if table else f"{name}.{small}.out"),
                large: GAME / "expected/perf" / f"{name}.{large}.out"}
    cc = os.environ.get("CC", "cc")
    arms = ("native" if canonical else "ordinary", "off", "on", "c")
    builds = {}
    source = GAME / f"ports/c/{name}.c"
    probe_arms = ("on",)
    if array_reuse_entry:
        arms = entry.ARMS
        probe_arms = entry.OPTIMIZED
        original = controlled = work / original.name
        source = work / source.name
        shutil.copyfile(entry.source_path("wpo"), original)
        shutil.copyfile(entry.source_path("c"), source)
        expected = entry.expected_outputs()
        outputs = {arm: {} for arm in entry.BUILDS}
        probe_logs = {arm: {} for arm in probe_arms}

    def run(cmd, settings=None, stdin=None):
        return subprocess.run(cmd, env={**env, **(settings or {})}, cwd=work, stdin=stdin,
                              capture_output=True, timeout=240)

    def build(arm, probe=False):
        target = work / (arm + ("-probe" if probe else ""))
        src = source if arm == "c" else original if arm == arms[0] else controlled
        settings = entry.build_settings(target.name) if array_reuse_entry else {switch: str(int(arm == "on"))}
        if (indices or reuse) and arm in ("off", "on"):
            settings["BENDER_WPO_F64_FLOW"] = "1"
        if (induction or nested) and arm in ("off", "on"):
            settings["BENDER_WPO_S32_FLOW"] = "1"
            if nested:
                settings["BENDER_WPO_INDUCTION"] = "1"
            if shadow:
                settings["BENDER_WPO_NESTED_INDUCTION"] = "1"
        if arm == "c":
            cmd = [cc, *C_FLAGS, src, "-o", target, "-lm"]
        elif probe:
            # The table lookup probe logs every committed reuse, so it runs at check size only.
            if not array_reuse_entry:
                from wpo_spec_layout import WPO
                settings.update(WPO, BENDER_WPO_SPEC="1", BENDER_WPO_PGO="1")
            flag = "TABLE_REUSE" if table else "LOOP_STRIP"
            cmd = [CLI, "--aot", src, "--native", "--no-jit", "--no-auto-pgo", "--native-telemetry",
                   "--ldflags", f"-DBENDER_NATIVE_{flag}_PROBE", "-o", target]
        else:
            cmd = [CLI, "build", src, "--no-wpo" if arm == "native" else "--wpo",
                   "--no-pgo", "--no-jit", "--no-incremental", "-o", target]
        result = run(cmd, settings)
        log = target.with_suffix(".log")
        log.write_bytes(result.stdout + result.stderr)
        result.check_returncode()
        info = dict(source=digest(src), binary=digest(target), settings=settings)
        if array_reuse_entry:
            info["log"] = digest(log)
        if arm != "c":
            directory = work / (target.name + "-native")
            generated = directory / "native.c"
            info["native"] = digest(generated)
            if array_reuse_entry:
                info.update(entry.guard_sites(generated.read_bytes(), target.name))
                builds[target.name] = info
                return
            code = generated.read_text()
            marker = {"fannkuch": "int32_t nxls_raw_", "nbody": "->foreign_nan || !",
                      "k-nucleotide": "if (bender_native_table_get_reuse("}[name]
            if array_induction:
                marker = "/* array induction index */"
            if array_reuse:
                marker = "/* array read reuse */"
            if induction or nested:
                marker = "/* nested s32 induction index */" if nested else "/* s32 induction index */"
                if shadow:
                    info["nested_sites"] = code.count(marker)
                    marker = "/* nested s32 exact shadows */"
                if ("int32_t nxls_raw_" in code) != (arm in ("off", "on")):
                    raise ValueError(f"{name}/{arm}: wrong signed-vector flow selection")
            if indices or reuse:
                marker = "/* tvec index "
                if reuse:
                    marker = ") NXLS_VECTOR_REUSE_TEST_HIT();"
                info["dominated"] = code.count("/* tvec index dominated bounds */")
                info["fp_indices"] = code.count("double nxls_ky_ = ")
                if ("->foreign_nan || !" in code) != (arm in ("off", "on")):
                    raise ValueError(f"{name}/{arm}: wrong double-vector flow selection")
            info["sites"] = code.count(marker)
            if bool(info["sites"]) != (arm == "on"):
                raise ValueError(f"{name}/{arm}: unexpected emission ({info['sites']} sites)")
        builds[target.name] = info

    def retain_output(arm, n, stdout):
        path = work / f"output-{arm}-{n}.out"
        path.write_bytes(stdout)
        outputs[arm][n] = digest(path)

    def launch(arm, n, settings=None, retain=False):
        cmd = [CLI, "--no-jit", "-w", "0", controlled] if arm == "vm" else [work / arm]
        if not table:
            cmd.append(str(n))
        with (inputs[n] if table else Path(os.devnull)).open("rb") as stdin:
            start = time.perf_counter_ns()
            result = run(cmd, settings, stdin)
            elapsed = (time.perf_counter_ns() - start) / 1e6
        if arm.endswith("-probe"):
            if result.returncode or result.stdout != expected[n].read_bytes():
                raise ValueError(f"{name}: probe result differs")
            if array_reuse_entry:
                mode = arm.removesuffix("-probe")
                retain_output(arm, n, result.stdout)
                log = work / f"reuse-{mode}-{n}.log"
                log.write_bytes(result.stderr)
                probe_logs[mode][n] = digest(log)
                return entry.probe_events(result.stderr)
            if table:
                return result.stderr.splitlines().count(b"wpo-table-reuse committed")
            if array_induction:
                return sum(map(int, re.findall(rb"^array-strip: inducted=(\d+)$", result.stderr, re.M)))
            if array_reuse:
                (work / f"reuse-{n}.log").write_bytes(result.stderr)
                return sum(map(int, re.findall(rb"^array-reuse: reused=(\d+)$", result.stderr, re.M)))
            if nested:
                if shadow:
                    builds["on-probe"]["accesses"] = sum(map(int, re.findall(
                        rb"^typed-nested-strip: inducted=(\d+)$", result.stderr, re.M)))
                    return sum(map(int, re.findall(rb"^typed-nested-strip: shadows=(\d+)$", result.stderr, re.M)))
                return sum(map(int, re.findall(rb"^typed-nested-strip: inducted=(\d+)$", result.stderr, re.M)))
            if induction or reuse:
                counts = re.findall(rb"^typed-strip: reused=(\d+) inducted=(\d+)$", result.stderr, re.M)
                return sum(int(row[int(induction)]) for row in counts)
            fn = "advance" if name == "nbody" else "fannkuch-core"
            manifest = (work / "on-probe-native/native-executors.txt").read_text()
            ident, = re.findall(rf"^(\d+) {fn}$", manifest, re.M)
            pattern = rf"loop-strip-spec-probe nxls_nx_{ident}_\d+ active=(\d+)"
            return sum(map(int, re.findall(pattern, result.stderr.decode())))
        checked_output(result, expected[n].read_bytes(), native=arm not in ("c", "vm"))
        if retain:
            retain_output(arm, n, result.stdout)
        return elapsed

    launch("vm", small)
    for arm in probe_arms:
        build(arm, True)
    if array_reuse_entry:
        events = {arm: {n: launch(arm + "-probe", n) for n in (small, large)} for arm in probe_arms}
    else:
        events = launch("on-probe", small)
        if not events:
            raise ValueError(f"{name}: no live probe events")
        if array_reuse:
            large_events = launch("on-probe", large)
            if not large_events:
                raise ValueError(f"{name}: no reuse on the timed input")
    for arm in arms:
        build(arm)
        launch(arm, small, retain=array_reuse_entry)
        if arm != "c":
            launch(arm, small, FORCED)
        launch(arm, large, retain=array_reuse_entry)  # warmup; all timed processes start fresh
    if builds["off"]["source"] != builds["on"]["source"]:
        raise ValueError("paired sources differ")
    if array_reuse_entry:
        entry.check_pair(builds)
    elif builds["on"]["native"] != builds["on-probe"]["native"]:
        raise ValueError("instrumented code differs from timed code")
    if shadow and (not builds["on-probe"]["accesses"] or not builds["on"]["nested_sites"]
                   or builds["on"]["nested_sites"] != builds["off"]["nested_sites"]):
        raise ValueError("missing nested execution or unmatched inner-loop lowering")
    blocks = []
    if not verify:
        for i in range(4):
            order = [arms[(i + j) % 4] for j in (0, 1, 3, 2)]
            for rotation in (order, order[::-1]):
                blocks.append({a: launch(a, large) for a in rotation})
    result = dict(small=small, large=large, builds=builds, checks={n: digest(f) for n, f in expected.items()},
                   probe=entry.PROBE if array_reuse or array_reuse_entry else "array induction accesses" if array_induction else
                   "nested shadow entries" if shadow else "nested induction indices" if nested else
                  "reused loads" if reuse else "induction indices" if induction else
                  "committed stores" if table else "speculative strip entries", events=events,
                  blocks_ms=blocks, median_ms={a: statistics.median(b[a] for b in blocks) for a in arms}
                  if blocks else {}, wins=sum(b["on"] < b["off"] for b in blocks))
    if table:
        result["inputs"] = {n: digest(f) for n, f in inputs.items()}
    if array_reuse:
        result["large_events"] = large_events
        result["probe_logs"] = {n: digest(work / f"reuse-{n}.log") for n in (small, large)}
    if array_reuse_entry:
        result.update(outputs=outputs, probe_logs=probe_logs)
    print(name, result["probe"], events, result["median_ms"], "wins", result["wins"], flush=True)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--only", choices=SWITCHES)
    special = parser.add_mutually_exclusive_group()
    special.add_argument("--indices", action="store_true",
                        help="compare N-body index lowering with F64 flow on in both typed arms")
    special.add_argument("--reuse", action="store_true", help="compare N-body guarded f64 load reuse")
    special.add_argument("--induction", action="store_true", help="compare Fannkuch S32 induction checks")
    special.add_argument("--array-induction", action="store_true", help="compare ordinary array induction on the canonical Fannkuch source")
    special.add_argument("--array-reuse", action="store_true", help="compare ordinary array read reuse on canonical N-body")
    special.add_argument("--array-reuse-entry", action="store_true",
                         help="compare per-read and entry alias guards for ordinary array reuse on canonical N-body")
    special.add_argument("--array-transfer", action="store_true",
                         help="compare ordinary array transfer on canonical Fannkuch")
    special.add_argument("--nested", action="store_true", help="isolate inner-loop S32 induction")
    special.add_argument("--shadow", action="store_true", help="reuse integral inner-loop endpoints")
    parser.add_argument("--verify-only", action="store_true")
    args = parser.parse_args()
    if any((args.indices, args.reuse, args.induction, args.nested, args.shadow,
            args.array_induction, args.array_reuse, args.array_reuse_entry, args.array_transfer)):
        case = ("fannkuch" if any((args.induction, args.nested, args.shadow, args.array_induction,
                                   args.array_transfer)) else "nbody")
        if args.only and args.only != case:
            parser.error(f"this control only applies to {case}")
        args.only = case
    out = args.out.resolve()
    out.mkdir(parents=True)
    rev = subprocess.check_output(["git", "-C", ROOT, "rev-parse", "HEAD"], text=True).strip()
    version = subprocess.check_output([CLI, "-v"], text=True).strip()
    if not rev.startswith(version.rsplit("-", 1)[-1]) or subprocess.check_output(
            ["git", "-C", ROOT, "status", "--porcelain"]):
        raise ValueError("requires a clean checkout and a matching clean build")
    cc = os.environ.get("CC", "cc")
    if args.array_transfer:
        cc_path = shutil.which(cc)
        if cc_path is None:
            raise ValueError(f"C compiler not found: {cc}")
        cc = str(Path(cc_path).absolute())
    report = dict(revision=rev, platform=platform.platform(), compiler=version, sha256=digest(CLI),
                  cc=subprocess.check_output([cc, "--version"], text=True), workloads={})
    if args.array_transfer:
        build_inputs = transfer.toolchain_hashes()
        report.update(bender_path=str(CLI), cc_path=cc, build_inputs=build_inputs)
        report["workloads"]["fannkuch"] = transfer.measure(out / "fannkuch", args.verify_only, str(CLI), cc)
        if build_inputs != transfer.toolchain_hashes() or build_inputs["bender"] != report["sha256"]:
            raise ValueError("array transfer build inputs changed during measurement")
        (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")
        return
    for name in ([args.only] if args.only else SWITCHES):
        report["workloads"][name] = measure(out / name, name, args.verify_only,
                                           args.indices, args.reuse, args.induction, args.nested, args.shadow,
                                            args.array_induction, args.array_reuse, args.array_reuse_entry)
        (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()

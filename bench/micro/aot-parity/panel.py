"""AI-authored, user-directed offline matrix AOT parity and timing panel.

Usage after integration:
  python3 -B bench/micro/aot-parity/panel.py /path/to/new-scratch \
      --runtime /path/to/integrated-worktree

Use --smoke to build and verify without collecting timing blocks. Only smoke
permits a missing fill.py or small.py. See --help for input overrides.
The scored Bender images share one runtime archive and can load the same
small-matrix bundle. Julia runs the vendored port with its own assertions;
the bit-exact return, print and DGEMM gates compare the Bender arms only.
"""

import argparse
from datetime import datetime, timezone
import hashlib
import itertools
import json
import math
import os
from pathlib import Path
import platform
import re
import shutil
from statistics import median
import subprocess

import mandel_promote_check
from panel_build import (
    FIB_PUBLISHED, HERE, INDEX_PATCH, JULIA_SUITE, ORACLE, SUITE, WITNESS, Runner, arm_plan,
    generate_sources, hashes, replace_once, sha,
)

NAMES = (
    "recursion_fibonacci", "parse_integers", "userfunc_mandelbrot", "recursion_quicksort",
    "iteration_pi_sum", "matrix_statistics", "matrix_multiply", "print_to_file",
)
JULIA_FLAGS = (
    "--startup-file=no", "--history-file=no", "--threads=1,0", "--gcthreads=1,0",
    "--math-mode=ieee",
)
MATRIX_VALUES = 1_000_000


def table(stdout, allow_checks=False):
    tags = ("bender", "check") if allow_checks else ("bender", "julia")
    rows = {tag: {} for tag in tags}
    for line in stdout.splitlines():
        tag, name, number = line.split(",")
        if tag not in rows or name in rows[tag] or not math.isfinite(float(number)):
            raise ValueError(f"unexpected or duplicate suite row: {line}")
        if tag != "check" and float(number) <= 0:
            raise ValueError(f"nonpositive benchmark time: {line}")
        rows[tag][name] = number
    return rows


def checked_rows(label, stdout, tag, allow_checks=False):
    rows = table(stdout, allow_checks)
    if tuple(rows[tag]) != NAMES or (not allow_checks and any(rows[t] for t in rows if t != tag)):
        raise ValueError(f"{label}: wrong suite rows for {tag}: {rows}")
    if allow_checks and tuple(rows["bender"]) != NAMES:
        raise ValueError(f"{label}: incomplete suite")
    return rows[tag]


def verify_installation(label, stderr, build):
    if "WITHOUT BENDER_NATIVE_EXECUTORS" in stderr:
        raise ValueError(f"{label}: runtime has no native executor tier")
    count = re.findall(r"^native_init: available (\d+) frame executors$", stderr, re.M)
    if count != [str(len(build["executor_manifest"]))]:
        raise ValueError(f"{label}: native registry missing or inconsistent with the manifest")
    if stderr.splitlines().count(FIB_PUBLISHED) != int("fib_frame" in build):
        raise ValueError(f"{label}: unexpected fib-frame publication status")
    refused = re.findall(r"^native executor registration refused id=(\d+)$", stderr, re.M)
    expected = build["refused_executor_ids"]
    if set(refused) != set(expected):
        raise ValueError(f"{label}: registration refusals {refused}, expected {expected}")
    return refused


def verify_suite(root, runner, commands, builds, baseline):
    expected = json.loads(ORACLE.read_text())["validation"]["vm"]
    print_bytes = b"".join(f"{i} {i + 1}\n".encode("ascii") for i in range(1, 100_001))
    rows = {}
    cases = {"vm_reference": [runner.vm, baseline], **{a: c for a, c in commands.items() if a in builds}}
    for arm, cmd in cases.items():
        folder = root / arm
        folder.mkdir(exist_ok=True)
        dest = folder / "print-check.txt"
        overrides = {"BENDER_MICRO_CHECK_FILE": str(dest)}
        if arm == "vm_reference":
            overrides["BENDER_NATIVE_EXECUTORS"] = "0"
        profile = folder / "native-work.json"
        check = runner.run(folder / "suite-check", [*cmd, "--work-profile", profile] if arm in builds else cmd,
                           overrides=overrides)
        values = checked_rows(arm, check["stdout"], "check", allow_checks=True)
        printed = dest.read_bytes()
        actual = dict(values=values, print_bytes=len(printed), print_sha256=sha(dest))
        if actual != expected or printed != print_bytes:
            raise ValueError(f"{arm}: historical VM oracle or full print bytes changed: {actual}")
        if arm in builds:
            if actual != {k: rows["vm_reference"][k] for k in actual}:
                raise ValueError(f"{arm}: differs from live VM reference")
            check["refused_executor_ids"] = verify_installation(arm, check["stderr"], builds[arm])
            work = json.loads(profile.read_text())
            if not all(work["deterministic"][k] > 0 for k in ("native_entries", "native_ops")):
                raise ValueError(f"{arm}: emitted executors performed no installed work")
            excluded = builds[arm]["refused_executor_ids"]
            if any(str(row["id"]) in excluded for row in work["top_native_ops"]):
                raise ValueError(f"{arm}: selectively excluded fill ran natively")
            check["native_work"] = work
        elif "native_init:" in check["stderr"]:
            raise ValueError("VM reference unexpectedly initialized an executor image")
        rows[arm] = dict(actual, run=check, env_overrides=overrides)
    return rows


def witness_source(src):
    # Keep all workload definitions, change only the top-level call. The
    # forwarding dylib accepts exactly one DGEMM with the vendored 1000 size.
    return replace_once(src.read_text(), "\n(main)\n", '\n(printf "check,%.17g" (randmatmul 1000))\n')


def verify_witness(root, runner, builds, sources, oracle):
    lib = root / "dgemm-witness.dylib"
    compile_run = runner.run(root / "witness-build", [
        runner.cc, "-O2", "-ffp-contract=off", "-dynamiclib", WITNESS, "-o", lib,
    ])
    rows = {}
    ref = None
    for arm in ("vm_reference", *sources):
        if arm == "vm_reference":
            folder = root / arm
            driver = folder / "dgemm-check.ben"
            driver.write_text(witness_source(sources["baseline"]))
            cmd = [runner.vm, driver]
            build = {"sha256": hashes([driver])}
        else:
            binary, build = runner.build_witness_driver(
                sources[arm], witness_source(sources[arm]), folder=root / arm / "witness",
            )
            folder = binary.parent
            cmd = [binary]
        dest = folder / "matrix.bin"
        overrides = {"BENDER_BLAS_LIB": str(lib), "BENDER_MATRIX_DUMP": str(dest)}
        if arm == "vm_reference":
            overrides["BENDER_NATIVE_EXECUTORS"] = "0"
        check = runner.run(folder / "witness-check", cmd, overrides=overrides)
        expected = f"check,{oracle}\n"
        if check["stdout"] != expected or dest.stat().st_size != 3 * MATRIX_VALUES * 8:
            raise ValueError(f"{arm}: DGEMM did not return the exact oracle and record three full matrices")
        if arm in builds:
            check["refused_executor_ids"] = verify_installation(arm, check["stderr"], builds[arm])
        data = dest.read_bytes()
        if ref is None:
            ref = data
        elif data != ref:
            raise ValueError(f"{arm}: DGEMM bytes differ from the VM reference (full inputs or product)")
        width = MATRIX_VALUES * 8
        rows[arm] = dict(build=build, run=check, env_overrides=overrides, sha256=sha(dest),
                         part_sha256={label: hashlib.sha256(data[i*width:(i+1)*width]).hexdigest()
                                      for i, label in enumerate(("A", "B", "C"))})
    # The original witness checks every byte of initial C before forwarding;
    # its recorded bytes are A, B, and the completed C, in that order.
    return dict(compile=compile_run, library_sha256=sha(lib), snapshots=rows,
                identical_bytes=3 * MATRIX_VALUES * 8, initial_zero_bytes_checked=MATRIX_VALUES * 8)


def schedule(arms, cycles):
    n = len(arms)
    if n not in (5, 6, 7, 8, 9, 10):
        raise ValueError("scored panels must have five through ten arms")
    # A Williams order gives position balance; for odd n the reversed second
    # cycle balances directional carryover too.
    row = [0] + [(i+1)//2 if i % 2 else n-i//2 for i in range(1, n)]
    for cycle in range(cycles):
        for shift in range(n):
            order = [arms[(shift + i) % n] for i in row]
            yield order if cycle % 2 == 0 else order[::-1]


def score(root, runner, block, arm, cmd, build=None):
    before = os.getloadavg()
    sample = runner.run(root / f"b{block:02d}-{arm}", cmd)
    after = os.getloadavg()
    warm = checked_rows(arm, sample["stdout"], "julia" if arm == "julia" else "bender")
    if build:
        verify_installation(arm, sample["stderr"], build)
    return dict(sample, kernel_min_of_five_ms={k: float(v) for k, v in warm.items()},
                process_ms=sample["elapsed_ms"], load_before=before, load_after=after)


def summarize(blocks, arms):
    result = {}
    for name in (*NAMES, "process_ms"):
        def value(block, arm):
            sample = block["samples"][arm]
            return sample["process_ms"] if name == "process_ms" else sample["kernel_min_of_five_ms"][name]

        values = {a: [value(b, a) for b in blocks] for a in arms}
        pairs = {}
        for denominator, numerator in itertools.combinations(arms, 2):
            if numerator == "julia":
                numerator, denominator = denominator, numerator
            pairs[f"{numerator}/{denominator}"] = [
                {"block": block["index"], "delta_ms": n - d, "ratio": n / d}
                for block, n, d in zip(blocks, values[numerator], values[denominator], strict=True)
            ]
        result[name] = dict(
            median_ms={a: median(times) for a, times in values.items()},
            paired=pairs,
            median_paired_delta_ms={p: median(r["delta_ms"] for r in v) for p, v in pairs.items()},
            median_paired_ratio={p: median(r["ratio"] for r in v) for p, v in pairs.items()},
        )
    return result


def command(*args, cwd=None):
    return subprocess.check_output(args, cwd=cwd, text=True, env={
        "PATH": "/usr/bin:/bin:/usr/sbin:/sbin", "LC_ALL": "C",
    }).strip()


def state(runtime):
    return dict(head=command("/usr/bin/git", "rev-parse", "HEAD", cwd=runtime),
                tracked_status=command("/usr/bin/git", "status", "--porcelain", "-uno", cwd=runtime))


def check_inputs(expected_hashes):
    changed = [p for p, h in expected_hashes.items() if not Path(p).is_file() or sha(Path(p)) != h]
    if changed:
        raise ValueError("build inputs or artifacts changed during panel:\n" + "\n".join(changed))


def save(path, receipt):
    pending = path.with_suffix(".tmp")
    pending.write_text(json.dumps(receipt, indent=2, allow_nan=False) + "\n")
    pending.replace(path)


def run(args):
    if platform.system() != "Darwin":
        raise ValueError("the existing full DGEMM forwarding witness requires macOS Accelerate")
    root = args.output.resolve()
    runtime = args.runtime.resolve()
    plan_paths = {"fill": args.fill.resolve(), "small": args.small.resolve()}
    if args.normal_prep:
        plan_paths["normal"] = args.normal_prep.resolve()
    if args.matrix_calls:
        plan_paths["amortize"] = HERE / "matrix_calls.py"
    plan, skipped = arm_plan(plan_paths, args.smoke)
    mandel_base = None
    if args.mandel_register:
        if platform.machine() != "arm64":
            raise ValueError("--mandel-register requires Apple Clang on macOS arm64")
        # Promote on the strongest combined control so one executable earns
        # both the amortized matrix calls and the exact-shape Mandelbrot loop.
        mandel_base = ("combined_amortized" if "combined_amortized" in plan
                       else "combined_normal" if "normal" in plan_paths else "combined")
        if mandel_base not in plan:
            raise ValueError("--mandel-register requires all combined-arm source transforms")
    if args.fib_frame and mandel_base != "combined_amortized":
        raise ValueError("--fib-frame requires the amortized combined control and --mandel-register")
    small_inputs = ([plan_paths["small"].with_name(f"small.{ext}") for ext in ("ben", "c")]
                    if "typed_only" in plan else [])
    normal_inputs = ([plan_paths["normal"].with_name(name) for name in ("normal-prep.ben", "normal.c")]
                     if "combined_normal" in plan else [])
    matrix_headers = []
    if small_inputs:
        matrix_headers = [small_inputs[1].with_name(name) for name in (
            "small_diag_probe.h", "small_crossings_probe.h", "small_amortized_kernel.h",
        ) if small_inputs[1].with_name(name).is_file()]
    if "combined_amortized" in plan and not any(p.name == "small_amortized_kernel.h" for p in matrix_headers):
        raise ValueError("--matrix-calls needs small.c with the metered amortized kernel")
    julia_path = shutil.which(args.julia)
    if julia_path is None:
        raise ValueError("Julia executable not found; supply --julia")
    julia = Path(julia_path).resolve()
    cc_path = shutil.which(args.cc) if args.cc else command("/usr/bin/xcrun", "--find", "clang")
    if not cc_path:
        raise ValueError("Clang executable not found; supply --cc")
    cc = Path(cc_path).resolve()
    sdk = command("/usr/bin/xcrun", "--show-sdk-path")
    build = runtime / "build"
    stamps = [p for p in (build / ".native-executors-mode", build / ".root-turn-reuse-mode",
                          build / ".amalgamation-mode") if p.is_file()]
    modes = {p.name: p.read_text().strip() for p in stamps}
    if modes.get(".native-executors-mode", "enabled") != "enabled":
        raise ValueError(f"expected an enabled, non-probe native runtime: {modes}")
    tools = [p for p in (runtime / "tools").rglob("*") if p.is_file() and p.suffix in {".ben", ".h", ".c"}]
    headers = [p for d in ("src/include", "src/conf") for p in (runtime / d).rglob("*.h")]
    build_log = [args.runtime_build_log.resolve()] if args.runtime_build_log else []
    linker = Path(command("/usr/bin/xcrun", "--find", "ld")).resolve()
    input_hashes = hashes([Path(__file__).resolve(), HERE / "panel_build.py", INDEX_PATCH, WITNESS,
                          SUITE, JULIA_SUITE, ORACLE, cc, julia, build / "bender", build / "bender.h",
                           build / "libbender.a", linker, *stamps, *headers, *tools, *build_log,
                           *small_inputs, *matrix_headers, *normal_inputs,
                           *(p for p in plan_paths.values() if p.is_file()),
                           *(mandel_promote_check.INPUTS if mandel_base else ())])
    root.mkdir(parents=True, mode=0o700, exist_ok=False)
    runner = Runner(root, runtime, cc, sdk)
    runtime_state = state(runtime)
    after_inputs = dict(input_hashes)
    runtime_artifacts = {str(p): input_hashes[str(p)] for p in (
        runner.vm, runner.archive, build / "bender.h", *stamps,
    )}
    obs = {
        "schema": 1, "authorship": "AI-authored AOT parity panel under user direction",
        "started_utc": datetime.now(timezone.utc).isoformat(),
        "mode": "unscored_smoke" if args.smoke else "full_panel",
        "cwd": str(runtime), "runtime_git": runtime_state,
        "machine": dict(platform=platform.platform(), machine=platform.machine(),
                        cpu=command("/usr/sbin/sysctl", "-n", "machdep.cpu.brand_string"),
                        logical_cpus=os.cpu_count(), macos=command("/usr/bin/sw_vers")),
        "compiler": dict(path=str(cc), version=command(cc, "--version"), sdk=sdk, linker=str(linker),
                         fp_contract="off for generated AOT/witness C; supplied runtime archive unchanged"),
        "shared_environment": runner.env, "measured_env_overrides": {},
        "runtime_modes": modes, "input_sha256": input_hashes,
        "baseline": "vendored Bender + existing row-offset index.patch + selective VM fill; "
                    "deny buffer-rand! and randmatmul in both lazy and explicit native admission for every arm" +
                    ("; all Bender arms format directly to the print buffer" if args.direct_print else ""),
        "quantum": "normal preemptive runtime quantum; no scheduler tuning override",
        "transforms": plan, "skipped_bender_arms": skipped, "builds": {}, "blocks": [],
    }
    if build_log:
        obs["runtime_build_log"] = str(build_log[0])
        obs["runtime_build_commands"] = [l for l in build_log[0].read_text().splitlines()
                                         if " -o build/bender " in l or " -o build/bender.o " in l
                                         or " build/libbender.a build/bender.o " in l]
    probe = runner.run(root / "julia-config", [julia, *JULIA_FLAGS, "-e",
        'using LinearAlgebra; println("version=", VERSION); '
        'println("threads=", Threads.nthreads()); println("interactive=", Threads.nthreads(:interactive)); '
        'println("blas_threads=", BLAS.get_num_threads()); println("blas=", BLAS.get_config())'])
    if not {"threads=1", "interactive=0", "blas_threads=1"}.issubset(probe["stdout"].splitlines()):
        raise ValueError(f"Julia is not using one compute thread and one BLAS thread: {probe['stdout']}")
    obs["julia"] = probe
    sources, obs["row_offset_patch"] = generate_sources(root, runner, plan_paths, plan, args.direct_print)
    if small_inputs:
        obs["small_module"] = runner.build_module(root, small_inputs[1], "small", "BENDER_SMALL_MATRIX_MODULE")
        after_inputs.update(obs["small_module"]["sha256"])
    if normal_inputs:
        obs["normal_module"] = runner.build_module(root, normal_inputs[1], "normal", "BENDER_NORMAL_PREP_MODULE")
        after_inputs.update(obs["normal_module"]["sha256"])
    if "combined_amortized" in plan:
        obs["amortized_matrix_module"] = runner.build_module(
            root, small_inputs[1], "amortized-matrix", "BENDER_AMORTIZED_MATRIX_MODULE",
            flags=("-DSMALL_MATRIX_AMORTIZE",),
        )
        after_inputs.update(obs["amortized_matrix_module"]["sha256"])
    commands = {}
    promoted_arm = f"{mandel_base}_mandel" if mandel_base else None
    fib_arm = f"{promoted_arm}_fib_frame" if args.fib_frame else None
    array_arm = f"{fib_arm}_array_regions" if args.array_regions else None
    if promoted_arm:
        sources[promoted_arm] = sources[mandel_base]
        obs["mandel_register"] = dict(control=mandel_base, promoted=promoted_arm,
                                     settings="telemetry off for matched executor only, all Bender arms")
    if fib_arm:
        sources[fib_arm] = sources[promoted_arm]
    if array_arm:
        sources[array_arm] = sources[fib_arm]
    for arm, src in sources.items():
        print(f"Build {arm}", flush=True)
        binary, receipt = runner.build(
            src, arm, mandel=(arm in (promoted_arm, fib_arm, array_arm)) if mandel_base else None,
            control=obs["builds"][mandel_base] if arm == promoted_arm else
            obs["builds"][promoted_arm] if arm == fib_arm else obs["builds"][fib_arm] if arm == array_arm else None,
            fib_frame=promoted_arm if arm == fib_arm else fib_arm if arm == array_arm else None,
            array_regions=arm == array_arm,
        )
        check_inputs(runtime_artifacts)
        obs["builds"][arm] = receipt
        after_inputs.update(receipt["sha256"])
        commands[arm] = [str(binary)]
    commands["julia"] = [str(julia), *JULIA_FLAGS, str(JULIA_SUITE)]
    obs["commands"] = commands
    print("Verify all eight exact results, full print bytes, and installed native work", flush=True)
    obs["suite_checks"] = verify_suite(root, runner, commands, obs["builds"], sources["baseline"])
    print("Verify both DGEMM inputs, zero output initialization, and complete product", flush=True)
    obs["dgemm"] = verify_witness(root, runner, obs["builds"], sources,
                                  obs["suite_checks"]["vm_reference"]["values"]["matrix_multiply"])
    # Validate the Julia assertions and warm any stdlib package caches outside
    # the scored blocks. This is not a Bender-vs-Julia bit-exactness claim.
    julia_check = runner.run(root / "julia-suite-check", commands["julia"])
    checked_rows("julia preflight", julia_check["stdout"], "julia")
    obs["julia_suite_check"] = julia_check
    if promoted_arm:
        print("Verify Mandelbrot poll/resume differential, full vectors, and native caller entries", flush=True)
        proof, artifacts = mandel_promote_check.verify(
            root, runner, sources[promoted_arm], mandel_base, promoted_arm,
            obs["builds"][promoted_arm], julia, JULIA_FLAGS, verify_installation,
        )
        obs["mandel_register"]["verification"] = proof
        after_inputs.update(artifacts)
    partial = root / "partial.json"
    save(partial, obs)
    check_inputs(after_inputs)
    if runtime_state != state(runtime):
        raise ValueError("runtime checkout changed during verification")
    if not args.smoke:
        for i, order in enumerate(schedule(list(commands), args.cycles), 1):
            print(f"Block {i}: {', '.join(order)}", flush=True)
            obs["blocks"].append(dict(index=i, order=order, samples={
                arm: score(root, runner, i, arm, commands[arm], obs["builds"].get(arm)) for arm in order
            }))
            save(partial, obs)
        obs["summary"] = summarize(obs["blocks"], commands)
        check_inputs(after_inputs)
        if runtime_state != state(runtime):
            raise ValueError("runtime checkout changed during timing blocks")
    obs["finished_utc"] = datetime.now(timezone.utc).isoformat()
    final = root / ("smoke.json" if args.smoke else "results.json")
    save(final, obs)
    partial.unlink()
    print(final)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("output", type=Path, help="new scratch directory, never overwritten")
    p.add_argument("--runtime", required=True, type=Path, help="already-built integrated Make worktree")
    p.add_argument("--runtime-build-log", type=Path, help="record the existing runtime build log hash and command excerpts")
    p.add_argument("--fill", type=Path, default=HERE / "fill.py")
    p.add_argument("--small", type=Path, default=HERE / "small.py")
    p.add_argument("--julia", default="julia", help="path or executable on PATH (not an updating shim)")
    p.add_argument("--cc", help="Clang path (default: xcrun --find clang)")
    p.add_argument("--smoke", action="store_true", help="skip all scored blocks; allows missing transforms")
    p.add_argument("--direct-print", action="store_true", help="apply direct decimal buffer formatting to all Bender arms")
    p.add_argument("--normal-prep", type=Path, help="add combined arm plus bulk normal fill; supply path to normal.py")
    p.add_argument("--matrix-calls", action="store_true",
                   help="add a metered amortized-module arm, requires --normal-prep")
    p.add_argument("--mandel-register", action="store_true",
                   help="add the combined arm with the exact-shape AOT Mandelbrot lowering")
    p.add_argument("--fib-frame", action="store_true",
                    help="add the exact Fibonacci frame arm on top of --matrix-calls --mandel-register")
    p.add_argument("--array-regions", action="store_true", help="compare ordinary AOT array regions on the sealed Fibonacci control image")
    p.add_argument("--cycles", type=int, default=1, help="one position-balanced block per arm per cycle (default: 1)")
    args = p.parse_args()
    if args.cycles < 1:
        p.error("--cycles must be positive")
    if args.matrix_calls and not args.normal_prep:
        p.error("--matrix-calls requires --normal-prep")
    if args.fib_frame and not (args.matrix_calls and args.mandel_register):
        p.error("--fib-frame requires --matrix-calls and --mandel-register")
    if args.array_regions and not args.fib_frame:
        p.error("--array-regions requires --fib-frame")
    run(args)

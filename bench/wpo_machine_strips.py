"""AI-authored, unscored comparison of machine strips and helpers on Game applications."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import statistics
import subprocess
from time import perf_counter_ns

from wpo_sites import ROOT, game_case, require


BENDER = ROOT / "build/bender"
BUILD_FLAGS = ("--production", "--no-pgo", "--no-jit", "--no-incremental")
ARMS = ("off", "on")
PAIRS = 8
# Fixed held-out inputs, sized using historical Game timings. The check inputs
# and their independent output fixtures come from the canonical Game runner.
SIZES = {"nbody": 110_000, "mandelbrot": 768, "spectralnorm": 512}
LARGE = {"nbody": 900_000, "mandelbrot": 1536, "spectralnorm": 1792}
REQUIRED = {"nbody": {"advance"}, "mandelbrot": {"mandel-iter"}, "spectralnorm": {"Au", "Atu"}}
FORCED = {"BENDER_NATIVE_FORCE_DEOPT": "1", "BENDER_NATIVE_NO_CONTINUATION": "1"}


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def checked_output(proc, expected, label):
    actual = sha256(proc.stdout)
    require(proc.stdout == expected,
            f"{label}: stdout SHA-256 {actual}, expected {sha256(expected)}")
    return actual


def selected_strips(log):
    entries = set(re.findall(
        rb"^wpo-machine-strip (\d+) (\S+) header=(\d+) pc=(\d+) resume=(\d+)$",
        log, re.MULTILINE,
    ))
    strips = [
        ("strip_ops", ident.decode(), name.decode(), int(header), int(start), int(resume))
        for ident, name, header, start, resume in entries
    ]
    helpers = set(re.findall(
        rb"^wpo-machine-helper (\S+) (\S+) pc=(\d+) resume=(\d+)$", log, re.MULTILINE,
    ))
    return sorted(strips + [
        ("helper_ops", ident.decode(), name.decode(), None, int(start), int(resume))
        for ident, name, start, resume in helpers
    ])


def probe_receipt(path, plan, workload):
    sidecar = path.with_name(path.name + ".sites.json")
    raw = sidecar.read_bytes()
    data = json.loads(raw)
    require(data["schema"] == 1 and data["dropped"] == data["truncated"] == 0,
            f"{sidecar}: incomplete site telemetry")
    require(bool(data["sites"]), f"{sidecar}: no original-PC counts")
    strip_sites = []
    for row in data["sites"]:
        require(0 <= row["pc"] < row["words"] and row["op"].startswith("JOP_"),
                f"{sidecar}: invalid original PC: {row}")
        for field in ("strip_ops", "helper_ops"):
            require(type(row[field]) is int and row[field] >= 0, f"{sidecar}: invalid {field}: {row}")
        if row["strip_ops"] or row["helper_ops"]:
            strip_sites.append({k: row[k] for k in (
                "source", "name", "line", "column", "pc", "word", "words", "op", "strip_ops", "helper_ops"
            )})
    # Emission includes cold variants, untaken PCs and literal loads.
    # Demand real arithmetic in every selected workload's hot functions.
    expected = {(field, name, pc) for field, _, name, _, start, resume in plan for pc in range(start, resume)}
    observed = {(field, row["name"], row["pc"]) for row in strip_sites
                for field in ("strip_ops", "helper_ops") if row[field]}
    require(observed <= expected, f"{sidecar}: unexpected PCs {sorted(observed - expected)}")
    if plan:
        missing = REQUIRED[workload] - {name for _, name, _ in observed}
        require(not missing, f"{sidecar}: missing hot functions {sorted(missing)}")
    return {
        "work_profile": path.name,
        "work_profile_sha256": sha256(path.read_bytes()),
        "sites": sidecar.name,
        "sites_sha256": sha256(raw),
        "strip_ops": sum(row["strip_ops"] for row in strip_sites),
        "helper_ops": sum(row["helper_ops"] for row in strip_sites),
        "strip_sites": strip_sites,
        "machine_misses": sum(row["machine_misses"] for row in data["sites"]),
    }


def qualify(run, out, name, verify_only, receipt, sizes):
    case = game_case(name)
    check_size, = case.args
    args_by_size = {"check": [check_size]}
    if not verify_only:
        args_by_size["held_out"] = [str(sizes[name])]

    oracle = {}
    receipt.update(
        source=str(case.source.relative_to(ROOT)),
        source_sha256=sha256(case.source.read_bytes()),
        inputs={}, builds={}, pairs=[],
    )
    for label, args in args_by_size.items():
        proc = run([BENDER, "--no-jit", case.source, *args])
        if label == "check":
            require(case.verify_stdout(proc.stdout), f"{name}: VM disagrees with the Game check fixture")
        require(bool(proc.stdout), f"{name}/{label}: empty VM output")
        oracle[label] = proc.stdout
        receipt["inputs"][label] = {"args": args, "vm_stdout_sha256": sha256(proc.stdout)}

    commands = {}
    for kind in ("timed", "probe"):
        for arm in ARMS:
            exe = out / f"{kind}-{arm}"
            settings = {"BENDER_WPO_AOT_STRIPS": str(int(arm == "on")),
                        "BENDER_WPO_AOT_HELPERS": str(int(arm == "on")),
                        "BENDER_WPO_SITES": str(int(kind == "probe"))}
            build = [BENDER, "build", case.source, *BUILD_FLAGS, "-o", exe]
            logfile = out / f"{exe.name}.log"
            proc = run(build, log=logfile, **settings)
            plan = selected_strips(proc.stdout + proc.stderr)
            require(bool(plan) == (arm == "on"),
                    f"{name}/{exe.name}: expected machine strip selection only in the enabled arm")
            generated = (out / f"{exe.name}-native/native.c").read_bytes()
            if kind == "timed":
                require(b"bender_native_work_event(" not in generated,
                        f"{name}/{arm}: site instrumentation in timed native source")
            else:
                require(plan == receipt["builds"][f"timed-{arm}"]["strip_plan"],
                        f"{name}/{arm}: machine strip selection differs between timed and probe images")
            runs = {}
            receipt["builds"][exe.name] = dict(
                argv=list(map(str, build)), env=settings, build_log=logfile.name,
                bytes=exe.stat().st_size, binary_sha256=sha256(exe.read_bytes()),
                native_c_sha256=sha256(generated), strip_plan=plan, runs=runs,
            )
            for label, args in args_by_size.items():
                run_label = f"{name}/{exe.name}/{label}"
                if kind == "probe":
                    profile = out / f"{exe.name}-{label}.json"
                    proc = run([exe, "--work-profile", profile, *args], BENDER_WPO_SITES="1")
                    stdout = checked_output(proc, oracle[label], run_label)
                    runs[label] = dict(stdout_sha256=stdout, **probe_receipt(profile, plan, name))
                else:
                    command = [exe, *args]
                    stdout = checked_output(run(command), oracle[label], run_label)
                    forced = checked_output(run(command, **FORCED), oracle[label], run_label + "/forced")
                    runs[label] = dict(stdout_sha256=stdout, forced_stdout_sha256=forced)
                    if label == "held_out":
                        commands[arm] = command
    return commands, oracle.get("held_out")


def measure(out, verify_only, large=False):
    settings = dict(BENDER_JIT="off", BENDER_NO_PROFILE="1", BENDER_LANES="0",
                    BENDER_NUM_THREADS="1", BENDER_NATIVE_LOOP_STRIP="1",
                    BENDER_TOOLS=str(ROOT / "tools"), XDG_CACHE_HOME=str(out / "cache"), LC_ALL="C")
    env = {key: value for key, value in os.environ.items() if not key.startswith("BENDER_")}
    env.update(settings)

    def run(argv, *, log=None, **options):
        proc = subprocess.run(argv, cwd=out, env={**env, **options}, stdin=subprocess.DEVNULL,
                              capture_output=True, timeout=300)
        if log is not None:
            log.write_bytes(proc.stdout + proc.stderr)
        require(proc.returncode == 0,
                f"{argv}: exit {proc.returncode}: {proc.stderr[-4000:].decode(errors='replace')}")
        return proc

    out.mkdir(parents=True, exist_ok=True)
    require(not any(out.iterdir()), f"--out must be empty: {out}")
    results = out / "results.json"
    report = dict(
        schema=1, authorship="AI-authored",
        scope="Unscored Bender AOT on/off diagnostic; no cross-runtime peers or Game scores",
        revision=run(["git", "-C", ROOT, "rev-parse", "HEAD"]).stdout.decode().strip(),
        compiler_sha256=sha256(BENDER.read_bytes()), platform=platform.platform(),
        logical_cpus=os.cpu_count(), workers=1, env=settings, forced_env=FORCED,
        metric="Fresh-process wall time, including output capture; on/off ratio (lower is faster)",
        planned_pairs=0 if verify_only else PAIRS, verify_only=verify_only, large=large,
        status="qualifying", workloads={},
    )

    def save():
        pending = results.with_suffix(".tmp")
        pending.write_text(json.dumps(report, indent=2, allow_nan=False) + "\n")
        pending.replace(results)

    save()
    qualified = {}
    for name in SIZES:
        case_out = out / name
        case_out.mkdir()
        receipt = report["workloads"][name] = {}
        qualified[name] = qualify(run, case_out, name, verify_only, receipt, LARGE if large else SIZES)
        save()

    if not verify_only:
        report["status"] = "measuring"
        for name, (commands, oracle) in qualified.items():
            receipt = report["workloads"][name]
            for index in range(PAIRS):
                order = ARMS if index % 2 == 0 else ARMS[::-1]
                pair = dict(pair=index + 1, order=order, load_before=os.getloadavg(), runs={})
                for arm in order:
                    start = perf_counter_ns()
                    proc = run(commands[arm])
                    elapsed = perf_counter_ns() - start
                    stdout = checked_output(proc, oracle, f"{name}/pair {index + 1}/{arm}")
                    pair["runs"][arm] = dict(elapsed_ns=elapsed, stdout_sha256=stdout)
                pair["load_after"] = os.getloadavg()
                pair["on_over_off"] = pair["runs"]["on"]["elapsed_ns"] / pair["runs"]["off"]["elapsed_ns"]
                receipt["pairs"].append(pair)
                save()
            receipt["median_ms"] = {
                arm: statistics.median(pair["runs"][arm]["elapsed_ns"] for pair in receipt["pairs"]) / 1e6
                for arm in ARMS
            }
            receipt["median_paired_on_over_off"] = statistics.median(
                pair["on_over_off"] for pair in receipt["pairs"]
            )
        ratios = {name: row["median_paired_on_over_off"] for name, row in report["workloads"].items()}
        report["summary"] = dict(
            median_paired_on_over_off=ratios,
            geometric_mean_on_over_off=statistics.geometric_mean(ratios.values()),
        )
        print(json.dumps(report["summary"], indent=2))
    report["status"] = "complete"
    save()
    print(f"{'Verified check-size parity and strip sites' if verify_only else 'Completed unscored comparison'}: {results}")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True, help="empty directory for images and receipts")
    parser.add_argument("--verify-only", action="store_true",
                        help="build both image pairs and verify canonical check inputs without timing")
    parser.add_argument("--large", action="store_true", help="use larger held-out inputs to reduce startup noise")
    args = parser.parse_args(argv)
    measure(args.out.resolve(), args.verify_only, args.large)


if __name__ == "__main__":
    main()

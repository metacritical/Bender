"""AI-authored matched pi and full-suite panel for two Make-built runtime archives."""
import argparse
import hashlib
import json
from pathlib import Path
import platform
import runpy
import shutil
from statistics import geometric_mean, median
import subprocess

HERE = Path(__file__).resolve().parent
PI_RUNNER = HERE / "run.py"
SUITE_RUNNER = HERE.parent / "vm-pgo/run.py"
pi = runpy.run_path(str(PI_RUNNER))
suite = runpy.run_path(str(SUITE_RUNNER))
REPO = pi["REPO"]
ORACLE = HERE.parent / "aot/results-2026-12-01.json"
ARMS = ("previous", "candidate")
SWITCH = "BENDER_ROOT_TURN_REUSE"
UNSET = ("PI_PROFILE", "PI_FUSE_TURN")
THREADS = {"OMP_NUM_THREADS": "1"}
LINK_FLAGS = ("-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
              "-DBENDER_AOT_NATIVE_INIT", "-Ibuild", "-Isrc/include")


def generated(base):
    return [Path(f"{base}.c"), Path(f"{base}-native/native.c")]


def runtime_hash(path, arm, *, archive=False):
    data = path.read_bytes()
    if archive and not data.startswith(b"!<arch>\n"):
        raise ValueError(f"{path}: expected a standalone Make-built static archive")
    # The real driver contains this getenv literal; reject a stale or swapped
    # archive, or a candidate image that did not pull the driver in at link time.
    has_driver = SWITCH.encode("ascii") + b"\0" in data
    if has_driver != (arm == "candidate"):
        raise ValueError(f"{path}: compiled root-turn mode does not match the {arm} arm")
    return hashlib.sha256(data).hexdigest()


def check_suite(cmd, dest, env, expected, print_oracle):
    proc = subprocess.run(cmd, cwd=REPO, text=True, capture_output=True, check=True,
                          env=dict(env, BENDER_MICRO_CHECK_FILE=str(dest)), timeout=120)
    rows = [line.split(",")[1:] for line in proc.stdout.splitlines() if line.startswith("check,")]
    if any(len(row) != 2 for row in rows) or tuple(row[0] for row in rows) != suite["NAMES"]:
        raise ValueError(f"{cmd[0]}: incomplete, repeated or reordered oracles: {rows}")
    printed = dest.read_bytes()
    actual = dict(values=dict(rows), print_bytes=len(printed), print_sha256=pi["digest"](dest))
    if actual != expected or printed != print_oracle:
        raise ValueError(f"{cmd[0]}: incorrect oracle values or printed bytes: {actual}")
    return dict(actual, stdout=proc.stdout, stderr=proc.stderr, print_path=str(dest))


def paired_summary(blocks, arms, references, measure):
    times = {arm: [measure(block[arm]) for block in blocks] for arm in arms}
    ratios = {
        f"candidate/{ref}": [c / r for c, r in zip(times["candidate"], times[ref])]
        for ref in references
    }
    return {
        "median": {arm: median(values) for arm, values in times.items()},
        "paired_geometric_ratio": {pair: geometric_mean(values) for pair, values in ratios.items()},
        "within_block_ratios": ratios,
    }


def run(root, previous_pi, suite_base, baseline_archive, candidate_archive):
    archives = dict(zip(ARMS, (baseline_archive, candidate_archive)))
    if baseline_archive.samefile(candidate_archive):
        raise ValueError("baseline and candidate must be distinct archives")
    archive_hashes = {str(path): runtime_hash(path, arm, archive=True) for arm, path in archives.items()}

    pi_sources, suite_sources = generated(previous_pi), generated(suite_base)
    julia_cmd = pi["commands"](previous_pi.parent)["julia"]
    cc, julia = shutil.which("cc"), shutil.which(julia_cmd[0])
    if not cc or not julia:
        raise RuntimeError("cc and Julia are required")
    cc, julia = (str(Path(cmd).absolute()) for cmd in (cc, julia))
    julia_cmd[0] = julia
    wrapped_env = "/usr/bin/env"
    inputs = [*pi_sources, *suite_sources, julia_cmd[-1], cc, julia, wrapped_env,
              Path(__file__).resolve(), PI_RUNNER, SUITE_RUNNER, ORACLE, REPO / "Makefile",
              *sorted((REPO / "src/include").glob("*.h"))]
    # The link flags prefer build/ headers when present.
    inputs.extend(sorted((REPO / "build").glob("*.h")))
    hashes = {str(path): pi["digest"](path) for path in inputs}
    hashes.update(archive_hashes)
    expected = json.loads(ORACLE.read_text())["validation"]["vm"]
    print_oracle = "".join(f"{i} {i + 1}\n" for i in range(1, 100001)).encode("ascii")

    env = dict(pi["env"](), **THREADS)
    for name in UNSET:
        env.pop(name, None)
    arm_env = {"julia": {}, "previous": {}, "candidate": {SWITCH: "1"}}
    settings = {key: value for key, value in env.items() if key.startswith("BENDER_") or key in (
        "JULIA_NUM_THREADS", "OPENBLAS_NUM_THREADS", "VECLIB_MAXIMUM_THREADS", *THREADS)}
    settings.update({name: None for name in (*UNSET, SWITCH, "BENDER_MICRO_CHECK_FILE")})
    root.mkdir(mode=0o700, parents=True, exist_ok=False)
    partial = root / "partial.json"
    receipt = {
        "authorship": "AI-authored integrated root-turn reuse panel",
        "host": platform.platform(),
        "cwd": {"link_and_suite": str(REPO), "matched": str(Path.cwd())},
        "archive_inputs": {
            arm: {"path": str(archives[arm]),
                  "expected_make_settings": {"NATIVE_EXECUTORS": "1", "ROOT_TURN_REUSE": str(int(arm == "candidate"))}}
            for arm in ARMS
        },
        "settings": settings,
        "runtime_overrides": arm_env,
        "input_sha256": hashes,
        "output_sha256": {},
        "links": {},
        "suite_checks": {},
        "suite_blocks": [],
        "suite_run_order": [],
    }

    def checkpoint():
        tmp = root / "partial.json.tmp"
        tmp.write_text(json.dumps(receipt, indent=2, allow_nan=False) + "\n")
        tmp.replace(partial)

    # Compile the same two generated units with the same flags in both arms.
    # The candidate feature belongs to its supplied archive, not these units.
    def link(workload, sources):
        commands = {}
        for arm in ARMS:
            binary = root / f"{workload}-{arm}"
            cmd = list(map(str, [cc, *LINK_FLAGS, *sources, archives[arm], "-lm", "-lpthread", "-o", binary]))
            receipt["links"][binary.name] = cmd
            checkpoint()
            subprocess.run(cmd, cwd=REPO, env=env, check=True)
            receipt["output_sha256"][str(binary)] = runtime_hash(binary, arm)
            commands[arm] = [str(binary)]
        return commands

    checkpoint()
    pi_cmds = {"julia": julia_cmd, **link("pi", pi_sources)}
    suite_cmds = link("suite", suite_sources)
    # panel() builds its own environment. Use the same wrapper for all three
    # arms so candidate-only activation does not add asymmetric launch overhead.
    prefix = [wrapped_env, *(item for key in UNSET for item in ("-u", key)),
              *(f"{key}={value}" for key, value in THREADS.items())]
    matched_cmds = {
        arm: [*prefix, *(f"{key}={value}" for key, value in arm_env[arm].items()), *map(str, cmd)]
        for arm, cmd in pi_cmds.items()
    }
    receipt["commands"] = {"matched": matched_cmds, "suite": suite_cmds}
    for arm, cmd in suite_cmds.items():
        dest = root / f"suite-{arm}.txt"
        receipt["suite_checks"][arm] = check_suite(cmd, dest, dict(env, **arm_env[arm]), expected, print_oracle)
        receipt["output_sha256"][str(dest)] = receipt["suite_checks"][arm]["print_sha256"]
        checkpoint()

    matched_dir = root / "matched"
    matched_dir.mkdir()
    pi["panel"](matched_dir, matched_cmds)  # Six balanced fresh-process blocks.
    panel_file = matched_dir / "panel.json"
    receipt["matched"] = matched = json.loads(panel_file.read_text())
    matched["run_order"] = [list(block) for block in matched["blocks"]]
    receipt["output_sha256"][str(panel_file)] = pi["digest"](panel_file)
    checkpoint()

    blocks = receipt["suite_blocks"]
    for i in range(8):
        order = ARMS if i % 2 == 0 else ARMS[::-1]
        blocks.append({arm: suite["run_suite"](suite_cmds[arm], "bender", dict(env, **arm_env[arm]))
                       for arm in order})
        receipt["suite_run_order"].append(order)
        checkpoint()

    def process_ms(launch):
        return 1000 * launch["wall_s"]

    summary = {
        "matched_warm_ms": paired_summary(matched["blocks"], pi_cmds, ("previous", "julia"),
                                         lambda launch: median(launch["ms"])),
        "matched_process_ms": paired_summary(matched["blocks"], pi_cmds, ("previous", "julia"), process_ms),
        "suite_process_ms": paired_summary(blocks, ARMS, ("previous",), process_ms),
        "suite_kernel_ms": {
            name: paired_summary(blocks, ARMS, ("previous",), lambda launch: launch["kernel_ms"][name])
            for name in suite["NAMES"]
        },
    }
    # Guard against comparison inputs being replaced during relink or timing.
    for path, before in hashes.items():
        if pi["digest"](path) != before:
            raise ValueError(f"input changed during panel: {path}")
    receipt["summary"] = summary
    checkpoint()
    results = root / "results.json"
    partial.rename(results)

    def report(label, metric):
        ratios = metric["paired_geometric_ratio"]
        print(label, " ".join(f"{pair}={value:.4f}" for pair, value in ratios.items()))

    print("Paired geometric time ratios (lower is faster):")
    for label in ("matched_warm_ms", "matched_process_ms", "suite_process_ms"):
        report(label, summary[label])
    for label, metric in summary["suite_kernel_ms"].items():
        report(f"suite_kernel_ms/{label}", metric)
    print(results)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="new scratch output directory")
    parser.add_argument("previous_pi", type=Path, help="matched pi image base, with adjacent C inputs and pi.jl")
    parser.add_argument("suite_base", type=Path, help="full-suite image base, with adjacent C inputs")
    parser.add_argument("baseline_archive", type=Path, help="Make-built libbender.a (NATIVE_EXECUTORS=1 ROOT_TURN_REUSE=0)")
    parser.add_argument("candidate_archive", type=Path, help="Make-built libbender.a (NATIVE_EXECUTORS=1 ROOT_TURN_REUSE=1)")
    args = parser.parse_args()
    run(args.output.resolve(), args.previous_pi.resolve(), args.suite_base.resolve(),
        args.baseline_archive.resolve(), args.candidate_archive.resolve())

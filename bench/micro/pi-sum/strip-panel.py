"""AI-authored matched pi and eight-workload panel for two prebuilt scalar-strip versions."""
import argparse
import json
import os
from pathlib import Path
import runpy
from statistics import geometric_mean, median
import subprocess

HERE = Path(__file__).resolve().parent
pi = runpy.run_path(str(HERE / "run.py"))
suite = runpy.run_path(str(HERE.parent / "vm-pgo/run.py"))
ORACLE = HERE.parent / "aot/results-2026-12-01.json"
VERSIONS = ("previous", "candidate")


def check_suite(binary, dest, env, expected):
    stdout = subprocess.check_output([binary], cwd=pi["REPO"], text=True,
                                     env=dict(env, BENDER_MICRO_CHECK_FILE=str(dest)))
    rows = [line.split(",")[1:] for line in stdout.splitlines() if line.startswith("check,")]
    if tuple(name for name, value in rows) != suite["NAMES"]:
        raise ValueError(f"{binary}: incomplete or reordered check rows: {rows}")
    actual = dict(values=dict(rows), print_bytes=dest.stat().st_size, print_sha256=pi["digest"](dest))
    if actual != expected:
        raise ValueError(f"{binary}: expected {expected}, got {actual}")
    return actual


def kernel_summary(blocks, arms, references, kernel_ms):
    # Reduce each launch first; pair numerator and denominator within its block.
    times = {arm: [kernel_ms(block[arm]) for block in blocks] for arm in arms}
    return {
        "median_ms": {arm: median(samples) for arm, samples in times.items()},
        "paired_geometric_kernel_ratio": {
            f"candidate/{ref}": geometric_mean(c / r for c, r in zip(times["candidate"], times[ref]))
            for ref in references
        },
    }


def run(root):
    # panel() calls pi.env() afresh for every launch. Apply these overrides
    # before either harness constructs the child environment.
    os.environ.pop("PI_PROFILE", None)
    os.environ.update(OMP_NUM_THREADS="1", MKL_NUM_THREADS="1", BLIS_NUM_THREADS="1")
    env = pi["env"]()
    settings = {k: env[k] for k in (
        "BENDER_TOOLS", "BENDER_NATIVE_EXECUTORS", "BENDER_NO_PROFILE", "BENDER_TIMESLICE",
        "JULIA_NUM_THREADS", "OPENBLAS_NUM_THREADS", "VECLIB_MAXIMUM_THREADS",
        "OMP_NUM_THREADS", "MKL_NUM_THREADS", "BLIS_NUM_THREADS")}
    settings["PI_PROFILE"] = None

    commands = pi["commands"](root)
    arms = {name: commands[name] for name in ("julia", "sbcl", "node")}
    arms.update({name: [root / name] for name in VERSIONS})
    binaries = {name: root / f"suite-{name}" for name in VERSIONS}
    files = [pi["REPO"] / "build/libbender.a", suite["BENDER"], ORACLE]
    for binary in [root / "previous", root / "candidate", *binaries.values()]:
        files.extend((binary, binary.with_suffix(".c"), root / f"{binary.name}-native/native.c"))
    receipt = {
        "authorship": "AI-authored experiment",
        "settings": settings,
        "hashes": {str(path): pi["digest"](path) for path in files},
        "suite_argv": {name: [str(binary)] for name, binary in binaries.items()},
        "suite_checks": {}, "suite_blocks": [],
    }
    expected = json.loads(ORACLE.read_text())["validation"]["vm"]
    out = root / "strip-panel"
    out.mkdir(exist_ok=False)
    partial = out / "partial.json"
    # Image serialization can vary across builds. Link both sets of emitted
    # executors with the *same* image bytes and current runtime for each pair.
    cmds = []
    for prefix in ("", "suite-"):
        image = root / (prefix + "previous.c")
        for version in VERSIONS:
            name = prefix + version
            unit = root / (name + "-native/native.c")
            binary = out / name
            cmd = ["cc", "-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math",
                   "-ffp-contract=off", "-DBENDER_AOT_NATIVE_INIT", "-Ibuild", "-Isrc/include",
                   image, unit, pi["REPO"] / "build/libbender.a", "-lm", "-lpthread", "-o", binary]
            subprocess.run(cmd, cwd=pi["REPO"], check=True)
            cmds.append(list(map(str, cmd)))
            receipt["hashes"][str(binary)] = pi["digest"](binary)
            if prefix:
                binaries[version] = binary
            else:
                arms[version] = [binary]
    receipt["relink"] = cmds
    receipt["suite_argv"] = {name: [str(binary)] for name, binary in binaries.items()}

    def checkpoint():
        tmp = out / "partial.json.tmp"
        tmp.write_text(json.dumps(receipt, indent=2, allow_nan=False) + "\n")
        tmp.replace(partial)

    for name, binary in binaries.items():
        receipt["suite_checks"][name] = check_suite(binary, out / f"{name}.txt", env, expected)
        checkpoint()

    matched = out / "matched"
    matched.mkdir()
    pi["panel"](matched, arms)  # Checkpoints completed Williams blocks in matched/partial.json.
    panel = json.loads((matched / "panel.json").read_text())
    receipt["matched"] = panel
    panel["run_order"] = [list(block) for block in panel["blocks"]]
    checkpoint()

    blocks = receipt["suite_blocks"]
    for i in range(8):
        block = {}
        blocks.append(block)
        for name in (VERSIONS if i % 2 == 0 else reversed(VERSIONS)):
            block[name] = suite["run_suite"]([binaries[name]], "bender", env)
            checkpoint()

    receipt["suite_run_order"] = [list(block) for block in blocks]
    receipt["matched_kernel"] = kernel_summary(panel["blocks"], arms, ("previous", "julia"),
                                               lambda launch: median(launch["ms"]))
    receipt["suite_kernels"] = {
        name: kernel_summary(blocks, VERSIONS, ("previous",), lambda launch: launch["kernel_ms"][name])
        for name in suite["NAMES"]
    }
    receipt["median_wall_s"] = {
        "matched": {a: median(b[a]["wall_s"] for b in panel["blocks"]) for a in arms},
        "suite": {a: median(b[a]["wall_s"] for b in blocks) for a in VERSIONS},
    }
    checkpoint()
    results = out / "results.json"
    partial.rename(results)
    print(results)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("scratch", type=Path, help="prepared artifacts; strip-panel/ must not exist")
    run(parser.parse_args().scratch.resolve())

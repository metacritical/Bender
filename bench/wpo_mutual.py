"""AI-authored paired timing of a verified, public-domain recursive workload."""
import argparse
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess

from wpo_recursion import ROOT, PASSES, chez, digest, measure
from stalin import suite, takr


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--takr", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith("BENDER_")}
    env.update(BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_LANES="0")
    source = takr.stage(args.takr, out, "bender-aot-native")
    compiler = ROOT / "build/bender"
    commands = {}
    modes = ["off", "on", "mutual"]
    cc_version = subprocess.check_output(["cc", "--version"], text=True).splitlines()[0]
    if platform.machine() in ("arm64", "aarch64") and "clang" in cc_version.lower():
        modes.extend(["mutual-no-outline", "raw-mutual"])
    for mode in modes:
        flags = {f"BENDER_WPO_{key}": "1" for key in PASSES} if mode != "off" else {}
        if mode.startswith("mutual"):
            flags["BENDER_WPO_MUTUAL"] = "1"
        if mode == "raw-mutual":
            flags["BENDER_WPO_RAW_MUTUAL"] = "1"
        extra = ["--ldflags", "-mno-outline"] if mode == "mutual-no-outline" else []
        image = out / mode
        with (out / f"{mode}.log").open("wb") as log:
            subprocess.run([compiler, "--aot", source, "--native", "--no-jit",
                            "--no-auto-pgo", "-o", image, *extra], check=True, cwd=ROOT,
                           env=dict(env, BENDER_TOOLS=str(ROOT / "tools"), **flags),
                           stdout=log, stderr=subprocess.STDOUT, timeout=300)
        commands[mode] = [image]
        if mode == "raw-mutual":
            rows = (out / f"{mode}.log").read_text().splitlines()
            if sum(row.startswith("native-executor ") and row.endswith(" raw-mutual")
                   for row in rows) != 100:
                raise RuntimeError("incomplete raw Takr selection")
    c = takr.stage(args.takr, out, "c")
    lisp = takr.stage(args.takr, out, "sbcl")
    scheme = out / "takr.ss"
    scheme.write_text(suite.select_dialect(args.takr.read_text(), "Chez"))
    subprocess.run(["cc", "-O2", c, "-o", out / "c"], check=True)
    commands["c"] = [out / "c"]
    commands["sbcl"] = [shutil.which("sbcl"), "--noinform", "--no-sysinit",
                        "--no-userinit", "--script", lisp]
    commands["chez"] = [chez.executable(), "--script", scheme]
    report = {
        "revision": subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip(),
        "platform": platform.platform(), "passes": list(PASSES),
        "cc": cc_version,
        "stage1_sha256": digest(compiler),
        "source_sha256": {p.name: digest(p) for p in (source, c, lisp, scheme, args.takr)},
        "binary_sha256": {name: digest(Path(shutil.which(str(cmd[0]))))
                          for name, cmd in commands.items()},
        "executor_sha256": {name: digest(out / f"{name}-native/native.c")
                            for name in modes},
    }
    if "mutual-no-outline" in modes and report["executor_sha256"]["mutual"] != report["executor_sha256"]["mutual-no-outline"]:
        raise RuntimeError("outlining control changed generated C")
    report.update(measure(commands, suite.KNOWN_STDOUT["takr"], env))
    (out / "results.json").write_text(json.dumps(report, indent=2) + "\n")
    print(report["median_ms"])


if __name__ == "__main__":
    main()

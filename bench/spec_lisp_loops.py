"""AI-authored binary64 cross-check of three Bender modes and two SBCL policies."""
import json
import os
import platform
import re
import statistics
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory

from wpo_aot_loops import BENDER, KERNELS, ROOT, SOURCE, orders, parse


def run(*args):
    env = {k: v for k, v in os.environ.items() if not k.startswith("BENDER_")}
    env.update(BENDER_NO_PROFILE="1", BENDER_PATH=str(ROOT / "lib"))
    result = subprocess.run(args, cwd=ROOT, env=env, capture_output=True, timeout=300)
    if result.returncode or b"registration refused" in result.stderr:
        raise RuntimeError((args, result.returncode, result.stdout[-1000:], result.stderr[-1500:]))
    return result.stdout


def plain_source():
    # Keep the same algorithm, non-inlining boundary, double literals and timers.
    # Only the optimization policy and type declarations differ.
    source = (SOURCE / "loops.lisp").read_text()
    plain, count = re.subn(r"^\(declaim \(optimize .*\n|^ +\(declare \(double-float .*\n"
                           r"|^  \(declare \(type \(function .*\n +\(double-float n\)\n +\(type .*calls\)\)\n",
                           "", source, flags=re.M)
    if count != 9 or "(declare " in plain or "(optimize " in plain:
        raise ValueError("Review SBCL declarations before generating the default-policy peer")
    return plain


def panel(out):
    args = ["32768", "512"]
    source = SOURCE / "loops.ben"
    sbcl = ["sbcl", "--noinform", "--no-userinit", "--no-sysinit"]
    report = {"bender": run(BENDER, "-v").decode().strip(),
              "sbcl": run("sbcl", "--version").decode().strip(),
              "platform": platform.platform(), "args": args, "blocks": []}
    expected = parse(run(BENDER, source, *args))
    report["checksums"] = expected
    commands = {"source": [BENDER, source, *args, "time"]}
    for name, flag in (("aot", "--no-wpo"), ("wpo", "--wpo")):
        exe = out / name
        run(BENDER, "build", source, "--release", flag, "--no-pgo", "--no-incremental", "-o", exe)
        commands[name] = [exe, *args, "time"]
    plain = out / "plain.lisp"
    plain.write_text(plain_source())
    for name, src in (("default", plain), ("declared", SOURCE / "loops.lisp")):
        fasl = out / (name + ".fasl")
        run(*sbcl, "--non-interactive", "--eval",
            f"(compile-file {json.dumps(str(src))} :output-file {json.dumps(str(fasl))})")
        commands[name] = [*sbcl, "--script", fasl, *args]
    for order in orders(list(commands)):
        block = {"order": order, "ms": {}}
        for name in order:
            block["ms"][name] = parse(run(*commands[name]), expected, timed=True)
        report["blocks"].append(block)
    report["median_ms"] = {
        k: {name: statistics.median(b["ms"][name][k] for b in report["blocks"])
            for name in commands} for k in KERNELS}
    return report


if __name__ == "__main__":
    with TemporaryDirectory() as d:
        print(json.dumps(panel(Path(d)), indent=2))

"""AI-authored helpers for untimed, checkout-local extended regressions."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[3]


def run(argv, work, env, *, input_bytes=None, timeout=60):
    stdin = {"stdin": subprocess.DEVNULL} if input_bytes is None else {"input": input_bytes}
    return subprocess.run(argv, cwd=work, env=env, capture_output=True,
                          timeout=timeout, check=False, **stdin)


def build_image(bender, source, image, work, env, native):
    flags = ["--native", "--no-auto-pgo"] if native else []
    result = run([bender, "--no-jit", "--aot", source, *flags, "-o", image],
                 ROOT, env, timeout=240)
    if result.returncode or not image.is_file():
        detail = (result.stdout + result.stderr).decode(errors="replace")[-3000:]
        raise ValueError(f"AOT build failed for {source.name}:\n{detail}")


def regression_cli(description, check):
    parser = argparse.ArgumentParser(description=description)
    parser.add_argument("--bender", type=Path, default=ROOT / "build/bender",
                        help="built Bender CLI (default: checkout build/bender)")
    parser.add_argument("--native", action="store_true", help="build with native AOT enabled")
    args = parser.parse_args()
    if not args.bender.is_file() or not os.access(args.bender, os.X_OK):
        parser.error(f"Bender executable not found: {args.bender}; build this checkout first")
    try:
        with tempfile.TemporaryDirectory(prefix="bender-extended-check-") as temp:
            work = Path(temp).resolve()
            env = {k: v for k, v in os.environ.items() if not k.startswith("BENDER_")}
            env.update(LC_ALL="C", BENDER_JIT="off", BENDER_LANES="0", BENDER_NO_PROFILE="1",
                       BENDER_TOOLS=str(ROOT / "tools"))
            for key in ("HOME", "TMPDIR", "XDG_CACHE_HOME", "BENDER_AOT_TEST_ROOT"):
                dest = work / key.lower()
                dest.mkdir()
                env[key] = str(dest)
            check(args.bender.resolve(), args.native, work, env)
    except (OSError, ValueError, RuntimeError, subprocess.TimeoutExpired) as exc:
        print(f"Regression failed: {exc}", file=sys.stderr)
        return 1
    return 0


def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"stock source anchor changed; review the experimental variant: {old}")
    return text.replace(old, new, 1)


def check_output(result, expected, label):
    if result.returncode or result.stderr:
        detail = result.stderr.decode(errors="replace")[:600]
        raise ValueError(f"{label}: exit {result.returncode}, stderr: {detail}")
    if result.stdout != expected:
        expected_lines, got_lines = expected.splitlines(), result.stdout.splitlines()
        for i, (want, got) in enumerate(zip(expected_lines, got_lines), 1):
            if want != got:
                raise ValueError(f"{label}: line {i}: expected {want[:160]!r}, got {got[:160]!r}")
        raise ValueError(f"{label}: output bytes differ ({len(expected)} expected, {len(result.stdout)} actual)")

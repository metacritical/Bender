"""AI-authored cross-mode regression for a single saved fixture set."""
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

root = Path(__file__).resolve().parents[1]
vm = root / "build/bender"
source = root / "test/fixtures/spec-permutation-replay.ben"
env = dict(os.environ, BENDER_PATH=str(root / "lib"), BENDER_NO_PROFILE="1")


def run(*cmd):
    proc = subprocess.run(cmd, cwd=root, env=env, text=True, capture_output=True)
    if proc.returncode or "registration refused" in proc.stderr:
        raise RuntimeError(f"{cmd}: exit {proc.returncode}\n{proc.stdout[-2000:]}\n{proc.stderr[-2000:]}")
    return proc.stdout


with TemporaryDirectory() as d:
    cases = Path(d) / "rows.bin"
    run(vm, source, "save", cases)
    for mode in ("vm", "aot", "wpo"):
        cmd = [vm, source]
        if mode != "vm":
            exe = Path(d) / mode
            flag = "--wpo" if mode == "wpo" else "--no-wpo"
            run(vm, "build", source, "--release", flag, "--no-pgo", "--no-incremental", "-o", exe)
            cmd = [exe]
        actual = run(*cmd, "load", cases).splitlines()
        if actual != ["123", "132", "213", "231", "312", "321"]:
            raise RuntimeError(f"{mode}: unexpected replay output {actual!r}")
        print(f"{mode}: 6/6 permutations matched")

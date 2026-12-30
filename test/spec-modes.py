"""AI-authored end-to-end check: discover, shrink, persist and replay a failure."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
    corpus = Path(d) / "regression.bin"
    cmd = [sys.executable, "tools/spec-modes.py", "test/fixtures/spec-modes.ben",
           "--corpus", corpus, "--trials", "121"]
    env = dict(os.environ)
    env.pop("SPEC_MODE_FAULT", None)
    subprocess.run(cmd, env=env, check=True, cwd=root)
    failed = subprocess.run(cmd, env=dict(env, SPEC_MODE_FAULT="1"), cwd=root,
                            text=True, capture_output=True)
    if not failed.returncode or "ok/ok/bad-reference" not in failed.stderr or not corpus.is_file():
        raise RuntimeError(failed.stdout + failed.stderr)
    print("Detected the reference mismatch and saved the failing row")
    subprocess.run([*cmd, "--replay", corpus], env=env, check=True, cwd=root)

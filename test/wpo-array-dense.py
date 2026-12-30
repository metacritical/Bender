"""Check generated mixed-width loops against VM replay. AI-authored by OpenAI GPT-6.3 Astra."""
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "build/bender"
SOURCE = ROOT / "test/fixtures/wpo-array-dense.ben"
CASES = ("limit", "oversized", "empty", "negative", "growth", "alias", "unused", "signed", "normal")


def qualify(work):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), XDG_CACHE_HOME=str(work), TMPDIR=str(work),
               BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_NATIVE_EXECUTORS="1",
               BENDER_WPO_INCREMENTAL="0", BENDER_WPO_PGO="1", BENDER_WPO_UNBOXED="1",
               BENDER_WPO_GLOBAL_ARRAYS="1", BENDER_WPO_ARRAY_MATH="1", BENDER_WPO_ARRAY_MULTI="1",
               BENDER_TIMESLICE="0", BENDER_QUANTUM_REFILL="0", BENDER_EXECUTOR_LEAF_MIN_CALLS="0",
               BENDER_NATIVE_S1A="0", BENDER_NATIVE_S4="0", BENDER_NATIVE_LOOP_STRIPS="0")

    def run(*args, **settings):
        r = subprocess.run(args, env={**env, **settings}, cwd=work, stdin=subprocess.DEVNULL,
                           capture_output=True, timeout=180)
        if r.returncode:
            raise RuntimeError((args, r.stdout[-2000:], r.stderr[-4000:]))
        return r

    oracle = {case: run(CLI, "--no-jit", SOURCE, case, BENDER_NATIVE_EXECUTORS="0") for case in CASES}
    for dense in (0, 1):
        image = work / f"image{dense}"
        run(CLI, "--aot", SOURCE, "--native", "--no-auto-pgo", "--no-jit", "-o", image,
            "--ldflags", "-DBENDER_WPO_UNBOXED_PROBE", BENDER_WPO_ARRAY_DENSE=str(dense))
        code = (work / f"{image.name}-native/native.c").read_bytes()
        if code.count(b"/* WPO dense array storage */") != dense or code.count(b"/* WPO shared multiple writers */") != 1:
            raise ValueError(f"dense={dense}: missing helper or wrong storage")
        for force in (0, 1):
            for case in CASES:
                r = run(image, case, BENDER_NATIVE_FORCE_DEOPT=str(force))
                stderr = re.sub(rb"^(?:native_init: registered \d+ wrappers|wpo-unboxed .*)\n", b"", r.stderr, flags=re.M)
                hits = re.findall(rb"^wpo-unboxed write=(\d+)$", r.stderr, re.M)
                commit = not force and (case in ("limit", "empty", "signed", "normal") or
                                        (case == "unused" and not dense))
                if ((r.stdout, stderr) != (oracle[case].stdout, oracle[case].stderr)
                        or hits != ([b"1"] if commit else [])):
                    raise ValueError((case, dense, force, r.stdout, r.stderr, oracle[case].stdout))
            print(f"dense={dense} forced={force}: {len(CASES)} VM comparisons and counters matched")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(dir=ROOT.parent, prefix="dense-") as folder:
        qualify(Path(folder))

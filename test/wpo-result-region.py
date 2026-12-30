"""Compare committed caller continuations with fresh VM frames.

AI-authored by OpenAI GPT-6.3 Astra. Run make NATIVE_EXECUTORS=1 test-wpo-shared-arrays.
"""
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "test/fixtures/wpo-result-region.ben"
CASES = {"yes": 0, "no": 0, "sign": 0, "overload": 1, "zero": 1, "overflow": 1,
         "nonfinite": 1, "predicate": 0, "numeric": 0}
PROBE = re.compile(rb"^wpo-unboxed result=(\d+) recovered=(\d+)$", re.M)
WRITE = re.compile(rb"^wpo-unboxed write=(\d+)$", re.M)
SIGNED = re.compile(rb"^wpo-unboxed i32=(\d+)$", re.M)


def qualify(work):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), XDG_CACHE_HOME=str(work), TMPDIR=str(work),
               BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_NATIVE_EXECUTORS="1",
               BENDER_WPO_INCREMENTAL="0", BENDER_WPO_PGO="1", BENDER_WPO_UNBOXED="1",
               BENDER_WPO_GLOBAL_ARRAYS="1", BENDER_TIMESLICE="0", BENDER_QUANTUM_REFILL="0",
               BENDER_EXECUTOR_LEAF_MIN_CALLS="0", BENDER_NATIVE_S1A="0", BENDER_NATIVE_S4="0",
               BENDER_NATIVE_CONT_STATIC="0", BENDER_NATIVE_MAIN_REGION="0",
               BENDER_NATIVE_PRIVATE_CALLS="0", BENDER_NATIVE_SCALAR_STRIPS="0",
               BENDER_NATIVE_LOOP_STRIP="0", BENDER_NATIVE_LOOP_STRIPS="0")
    cli = ROOT / "build/bender"

    def run(*args, **settings):
        r = subprocess.run(args, env={**env, **settings}, cwd=work, stdin=subprocess.DEVNULL,
                           capture_output=True, timeout=180)
        if r.returncode:
            raise RuntimeError((args, r.stdout[-2000:], r.stderr[-4000:]))
        return r

    oracle = {case: run(cli, "--no-jit", SOURCE, case, BENDER_NATIVE_EXECUTORS="0") for case in CASES}
    for mode in ("off", "on", "signed", "exact"):
        use_signed = mode in ("signed", "exact")
        image = work / mode
        run(cli, "--aot", SOURCE, "--native", "--no-auto-pgo", "--no-jit", "-o", image,
            "--ldflags", "-DBENDER_WPO_UNBOXED_PROBE",
            BENDER_WPO_RESULT_REGIONS=str(int(mode != "off")),
            BENDER_WPO_I32_EXACT=str(int(mode == "exact")),
            BENDER_WPO_UNBOXED_LENGTH_I32=str(int(use_signed)))
        code = (work / f"{mode}-native/native.c").read_bytes()
        sites = code.count(b"/* WPO typed result region */")
        if sites != (0 if mode == "off" else 3):
            raise ValueError(f"{mode}: unexpected region count {sites}")
        if code.count(b"/* WPO exact i32 FP status */") != int(mode == "exact"):
            raise ValueError(f"{mode}: unexpected FP snapshot policy")
        if code.count(b"/* WPO checked i32 array write */") != int(use_signed):
            raise ValueError(f"{mode}: unexpected signed write selection")
        for force in (False, True):
            for case, recoveries in CASES.items():
                r = run(image, case, BENDER_NATIVE_FORCE_DEOPT=str(int(force)))
                stderr = re.sub(rb"^(?:native_init: registered \d+ wrappers|wpo-unboxed .*)\n", b"", r.stderr, flags=re.M)
                if (r.stdout, stderr) != (oracle[case].stdout, oracle[case].stderr):
                    raise ValueError((mode, force, case, r.stdout, r.stderr, oracle[case]))
                entries = 2 if case == "predicate" else 1
                counts = [] if mode == "off" else [(0, 0) if force else (entries, recoveries)]
                writes = [] if force or case in ("predicate", "numeric") else [1]
                signed = writes if use_signed else []
                if ([tuple(map(int, pair)) for pair in PROBE.findall(r.stderr)] != counts
                        or list(map(int, WRITE.findall(r.stderr))) != writes
                        or list(map(int, SIGNED.findall(r.stderr))) != signed):
                    raise ValueError((mode, force, case, counts, writes, r.stderr))
            print(f"{mode}, forced={force}: {len(CASES)} VM comparisons and execution counters matched")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(dir=ROOT.parent, prefix="result-region-") as folder:
        qualify(Path(folder))

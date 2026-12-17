"""AI-authored separate-object regression for the indexed-JIT divide guard."""
import os
from pathlib import Path
import platform
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def run():
    if platform.system() != "Darwin" or platform.machine() != "arm64":
        print("SKIP: indexed-JIT divide guard needs macOS ARM64")
        return
    cc = shlex.split(os.environ.get("CC", "cc"))
    common = [*cc, "-O2", "-std=c99", "-ffunction-sections",
              "-DBENDER_JIT_LOOP_PROBE=1", "-Isrc/include", "-Isrc/conf"]
    with tempfile.TemporaryDirectory(prefix="indexed-divide-policy-") as d:
        work = Path(d)

        def call(argv):
            subprocess.run(argv, cwd=ROOT, stdin=subprocess.DEVNULL,
                           check=True, timeout=90)

        for native in (False, True):
            native_flags = (["-DBENDER_NATIVE_EXECUTORS", "-DTEST_EXPECT_NATIVE"]
                            if native else ["-DBENDER_NO_NATIVE_EXECUTORS"])
            launcher = work / f"launcher-{native}.o"
            call([*common, *native_flags, "-c", "test/c/test-indexed-divide-policy.c", "-o", launcher])
            for shared in (False, True):
                flags = native_flags + (
                    ["-DBENDER_NATIVE_DIVIDE_SHARED=1"] if shared else [])
                runtime = work / f"runtime-{native}-{shared}.o"
                exe = work / f"test-{native}-{shared}"
                call([*common, *flags, "-c", "src/core/execmem.c", "-o", runtime])
                call([*cc, "-Wl,-dead_strip", launcher, runtime, "-o", exe])
                call([exe, "no" if shared else "yes"])
                print(f"launcher ordinary; runtime native={native} shared={shared}: ok")

        # Guard-removed control: the same runtime compiled in shared mode
        # must fail the refusal assertion, proving the witness exercises it.
        source = (ROOT / "src/core/execmem.c").read_text()
        guard = "#if BENDER_NATIVE_DIVIDE_AVAILABLE\n    /* The separately built launcher"
        assert source.count(guard) == 1
        mutant = work / "execmem-mutant.c"
        mutant.write_text(source.replace(guard, "#if 0\n    /* The separately built launcher"))
        runtime = work / "mutant.o"
        exe = work / "mutant"
        call([*common, "-Isrc/core", "-DBENDER_NATIVE_EXECUTORS",
              "-DBENDER_NATIVE_DIVIDE_SHARED=1",
              "-c", mutant, "-o", runtime])
        call([*cc, "-Wl,-dead_strip", work / "launcher-True.o", runtime, "-o", exe])
        failed = subprocess.run([exe, "no"], cwd=work, stdin=subprocess.DEVNULL,
                                capture_output=True, timeout=10)
        if failed.returncode == 0:
            raise AssertionError("guard-removed negative control was not detected")
        assert b"Assertion failed" in failed.stderr, failed.stderr
        print("guard-removed shared-runtime mutant: caught")


if __name__ == "__main__":
    run()

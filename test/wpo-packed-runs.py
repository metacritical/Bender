"""Replay emitted reversal runs with every group width on ARM64 Clang.
AI-authored by OpenAI GPT-6.3 Astra."""
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
CLI = BUILD / "bender"
FIXTURE = """(defn adjust [dst src]
  (def n (length dst))
  (for i 0 n (put dst i (src i)))
  (var count 72) (var k (dst 1))
  (while (not= k 1)
    (var i 1) (var j k)
    (while (< i j)
      (def t (dst i)) (put dst i (dst j)) (put dst j t) (++ i) (-- j))
    (-= count 3)
    (set k (dst 1)))
  count)
(defn process [dst src limit]
  (var total 0) (var i 0)
  (for pass 0 3
    (+= total (adjust dst src))
    (def old (src 1)) (set i 1)
    (while (< i limit) (put src i (src (+ i 1))) (++ i))
    (put src limit old))
  total)
(def a (array/new-filled 16 0))
(def b @[1 4 2 1 3 8 9 5 7 6 13 11 12 10 15 14])
(print (process a b 15))
(printf "%q %q" a b)
"""


def check(work):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_PATH=str(ROOT / "lib"),
               XDG_CACHE_HOME=str(work), BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_TIMESLICE="0")
    # Isolate reversal grouping from the production rotation and writer pair.
    # AI-authored by OpenAI GPT-6.3 Astra.
    env.update(BENDER_WPO_I32_ROTATION_TRACES="0", BENDER_WPO_I32_LOOKAHEAD="0")
    for name in ("BOUNDS", "EXACT", "FORWARD", "ENTRY", "RETAIN", "PACKED_BANKS"):
        env["BENDER_WPO_I32_" + name] = "1"

    def run(*argv, **extra):
        result = subprocess.run(argv, cwd=work, env={**env, **extra}, capture_output=True,
                                stdin=subprocess.DEVNULL, timeout=120)
        if result.returncode:
            raise RuntimeError(argv, result.returncode, result.stderr[-1800:])
        return result.stdout

    cc = [os.environ.get("CC", "clang"), *shlex.split(os.environ.get("WPO_REPLAY_FLAGS", "")),
          "-O3", "-std=c99", "-fwrapv", "-UNDEBUG",
          "-ffp-contract=off", "-fno-fast-math", "-DBENDER_NATIVE_TELEMETRY=0", "-I", work, "-I", BUILD,
          "-I", ROOT / "src/include", "-I", ROOT / "src/conf", "-iquote", ROOT / "src/core"]
    libs = [BUILD / "libbender.a", *shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -lpthread -ldl"))]
    fixture = work / "nonzero.ben"
    fixture.write_text(FIXTURE)
    for low, src, seed, stride in [(0, ROOT / "bench/benchmarksgame/fannkuch.ben", 0, 1), (1, fixture, 72, -3)]:
        args = ["7"] if not low else []
        expected = run(CLI, "--no-jit", src, *args, BENDER_NATIVE_EXECUTORS="0")
        for enabled in ("0", "1"):
            app = work / f"app{low}{enabled}"
            run(CLI, "build", src, "--production", "--backend", "c", "--no-jit", "--no-pgo",
                "--no-incremental", "-o", app, BENDER_WPO_I32_REVERSE_RUNS=enabled)
            unit = Path(str(app) + "-native/native.c")
            code = unit.read_text()
            assert code.count("Packed reversal run:") == int(enabled)
            assert "Composed rotation paths:" not in code and "Independent packed writers:" not in code
            assert "Packed interval reversal" in code
            for flags in ({}, dict(BENDER_TIMESLICE="1", BENDER_QUANTUM_REFILL="0"),
                          dict(BENDER_GC_VERIFY="1", BENDER_HEAP_VERIFY="1"), dict(BENDER_NATIVE_FORCE_DEOPT="1")):
                assert run(app, *args, **flags) == expected
        writer, = re.findall(r"static int (nx_wpo_unboxed_\d+_retained)_packed\(", code)
        entry = "int32_t turns = 0, swaps = 0;"
        assert code.count(entry) == 1
        (work / "run-probe.c").write_text(code.replace(entry, "++grouped; " + entry))
        binary = work / "replay"
        for width in range(5):
            run(*cc, f"-DWRITER={writer}", f"-DLOW={low}", f"-DLANE={low}", f"-DSEED={seed}",
                f"-DSTRIDE={stride}", f"-DBENDER_RETAIN_RUN_WIDTH={width}",
                ROOT / "test/c/wpo-packed-runs.c", *libs, "-o", binary)
            print(run(binary).decode(), end="")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="packed-runs-") as tmp:
        check(Path(tmp))

"""AI-authored linked VM training, native read execution and recovery checks."""
import json
import os
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
BENDER = ROOT / "build/bender"
SOURCE = ROOT / "test/fixtures/wpo-read-feedback.ben"


def check(base):
    env = {k: v for k, v in os.environ.items() if not k.startswith("BENDER_")}
    env.update(XDG_CACHE_HOME=str(base / "cache"), BENDER_JIT="off",
               BENDER_WPO_SITES="1", BENDER_WPO_PGO="1", BENDER_WPO_SCALAR="1",
               BENDER_AUTO_PGO_MIN_CALLS="1", BENDER_WPO_DIRECT="1",
               BENDER_WPO_INCREMENTAL="0", BENDER_NATIVE_EXECUTORS="1")
    exe = base / "app"

    def run(*args, **options):
        result = subprocess.run(args, cwd=base, stdin=subprocess.DEVNULL, capture_output=True,
                                env={**env, **options}, timeout=120)
        if result.returncode:
            raise RuntimeError((args, result.stdout, result.stderr))
        return result.stdout

    def build(hints, **settings):
        run(BENDER, "build", SOURCE, "--production", "--no-jit",
            "-o", exe, **settings)
        code = (base / "app-native/native.c").read_text()
        assert code.count("WPO trained read") == hints, code.count("WPO trained read")

    def oracle(mode):
        return run(BENDER, "--no-jit", SOURCE, mode, BENDER_NO_PROFILE="1")

    def profile(mode, function="read-loop"):
        work = base / "out.json"
        assert run(exe, "--work-profile", work, mode, BENDER_NO_PROFILE="1") == oracle(mode)
        data = json.loads(Path(str(work) + ".sites.json").read_text())
        assert data["dropped"] == data["truncated"] == 0
        rows = [r for r in data["sites"] if r["name"] == function]
        return tuple(sum(row[k] for row in rows) for k in
                     ("trained_read_hits", "trained_read_misses", "byte_reads"))

    build(0)
    assert profile("train") == (0, 0, 1200)
    assert profile("invalid") == (0, 0, 40)
    for mode, hints in [("train", 4), ("buf", 4), ("mixed", 0), ("vary", 0)]:
        assert run(exe, mode, BENDER_WPO_TRAIN_VM="1") == oracle(mode)
        build(hints)
        if hints:
            own = profile(mode)
            other = profile("buf" if mode == "train" else "train")
            assert own == (1200, 0, 0), own
            assert other[:2] == (0, 1200), other
            assert profile("invalid", "invalid") == (0, 5, 0)
            assert profile("invalid") == ((40, 20, 0) if mode == "train" else (0, 60, 40))
        hits, misses, byte_reads = profile("held")
        assert byte_reads > 0 and bool(hits) == bool(misses) == bool(hints)
        assert run(exe, "held", BENDER_NO_PROFILE="1", BENDER_NATIVE_FORCE_DEOPT="1",
                   BENDER_NATIVE_NO_CONTINUATION="1") == oracle("held")
        assert run(exe, "held", BENDER_NO_PROFILE="1", BENDER_GC_VERIFY="1",
                   BENDER_HEAP_VERIFY="1") == oracle("held")
        print(mode, "held-out hits/misses/ordinary byte reads:", hits, misses, byte_reads)
    # Both extrema must have exact support. Intermediate lengths and an
    # index valid only at the longer length go through the original ladder.
    # This code-generation option belongs to the build identity. Start a
    # fresh training epoch, then keep it constant over the whole group.
    env["BENDER_NATIVE_TWO_LENGTH_READ"] = "1"
    build(0)
    for mode in ("vary", "resize", "three"):
        assert run(exe, mode, BENDER_WPO_TRAIN_VM="1") == oracle(mode)
        build(0 if mode == "three" else 4)
        if mode == "three":
            assert profile(mode) == (0, 0, 4500)
        else:
            assert profile(mode) == (3000, 0, 0)
            counts = profile("bounds")
            assert counts == ((26, 19, 15) if mode == "vary" else (0, 45, 41)), counts
            print(mode, "two-length hits/misses/ordinary byte reads on bounds:", *counts)
            assert run(exe, "bounds", BENDER_NO_PROFILE="1", BENDER_NATIVE_FORCE_DEOPT="1",
                       BENDER_NATIVE_NO_CONTINUATION="1") == oracle("bounds")
            assert run(exe, mode, BENDER_NO_PROFILE="1", BENDER_GC_VERIFY="1",
                       BENDER_HEAP_VERIFY="1") == oracle(mode)
    build(0, BENDER_NATIVE_BYTE_READ="0", BENDER_NATIVE_TRAINED_READ="0")
    assert profile("held") == (0, 0, 0)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as directory:
        check(Path(directory))

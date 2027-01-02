"""Run one set of WPO options across calls, ordered sums and byte streams.
AI-authored by OpenAI GPT-6.3 Astra.
"""
import os
from pathlib import Path
import platform
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "build/bender"
GAME = ROOT / "bench/benchmarksgame"
PASSES = (
    "FOLD_DIFFERENCES", "FOLD_ROWS", "I32_EXACT", "I32_ENTRY", "I32_FORWARD",
    "I32_RETAIN", "I32_BOUNDS", "I32_PACKED_BANKS", "I32_ROTATION_TRACES",
    "I32_LOOKAHEAD", "CLOSED_IMAGE", "DELAY_FRAMEWORKS",
)
ROWS = "Independent ordered rows:"
WRITERS = "Independent packed writers:"
CASES = {
    "spectralnorm": (ROWS, False, ("15", "16", "17", "129")),
    "fannkuch": (WRITERS, True, ("3", "6", "7")),
    "revcomp": ("Leave one proven iteration", True, (None,)),
}


def check(work):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_NUM_THREADS="1",
               BENDER_TOOLS=str(ROOT / "tools"), BENDER_PATH=str(ROOT / "lib"),
               XDG_CACHE_HOME=str(work / "cache"))
    options = {"BENDER_WPO_" + key: "1" for key in PASSES}

    def run(*argv, data=b"", **changes):
        result = subprocess.run(argv, input=data, capture_output=True, timeout=120,
                                cwd=work, env={**env, **changes})
        assert result.returncode == 0, (argv, result.returncode, result.stderr[-1600:])
        return result.stdout

    for name, (marker, closed, sizes) in CASES.items():
        source = GAME / (name + ".ben")
        samples = []
        for size in sizes:
            args = [size] if size else []
            data = b"" if size else (GAME / "expected/input.1000.fa").read_bytes()
            reference = run(CLI, "--no-jit", source, *args, data=data, BENDER_NATIVE_EXECUTORS="0")
            assert reference
            samples.append((args, data, reference))

        # On macOS exercise the public defaults with no pass overrides.
        # Keep a separate control with WPO on and just these passes off.
        # AI-authored by OpenAI GPT-6.3 Astra.
        for mode in ("c", "direct", "control", "disabled"):
            exe = work / (name + "-" + mode)
            enabled = mode in ("c", "direct")
            selector = ["--backend", mode] if enabled else ["--backend", "c"]
            settings = {} if platform.system() == "Darwin" else options
            if mode == "disabled":
                selector, settings = ["--no-wpo"], options
            elif mode == "control":
                settings = dict.fromkeys(options, "0")
            run(CLI, "build", source, "--production", "--no-pgo", "--no-jit",
                "--no-incremental", *selector, "-o", exe, **settings)
            native = (work / (exe.name + "-native/native.c")).read_text()
            launcher = exe.with_suffix(".c").read_text()
            assert (marker in native) == (enabled or (mode == "control" and name == "revcomp")), (name, mode, marker)
            if name == "fannkuch":
                for label in ("next = nx_retain_", "Retained packed banks:", "Composed rotation paths:"):
                    assert (label in native) == enabled, (mode, label)
            assert ("bender_aot_bootstrap" in launcher) == (enabled and closed), (name, mode)
            assert "Packed reversal run:" not in native
            assert "Paired polynomial products" not in native
            # A direct build may use generated C for ineligible functions.
            # This is an integration check, not evidence of direct entry.
            if platform.system() == "Darwin":
                deps = run("otool", "-l", exe)
                assert deps.count(b"delay-init") == (5 if enabled else 0), (name, mode)
            for args, data, reference in samples:
                for settings in ({}, {"BENDER_TIMESLICE": "1", "BENDER_QUANTUM_REFILL": "0"},
                                 {"BENDER_NATIVE_FORCE_DEOPT": "1"},
                                 {"BENDER_HEAP_VERIFY": "1", "BENDER_GC_VERIFY": "1"}):
                    actual = run(exe, *args, data=data, **settings)
                    assert actual == reference, (name, mode, args, settings)
            print("PASS", name, mode, len(samples), "inputs, 4 execution modes")


if __name__ == "__main__":
    if platform.machine().lower() not in ("arm64", "aarch64") or platform.system() not in ("Darwin", "Linux"):
        raise SystemExit("requires native macOS or Linux ARM64 and Clang")
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as temp:
        check(Path(temp))

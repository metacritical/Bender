"""AI-authored linked WPO/JIT copy regression for Apple Silicon.

Requires a Clang build with DIRECT_JIT_LOOPS=1 and NATIVE_EXECUTORS=1.
Run with `python3 -B test/wpo-jit-copy.py`; --vm or WPO_MACHINE_BUILD can
select a different build, and BENDER_TOOLS can select its emitter tools.
"""

import argparse
from itertools import zip_longest
import os
from pathlib import Path
import re
import shlex
import subprocess
from tempfile import TemporaryDirectory


ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build"))
TOOLS = Path(os.environ.get("BENDER_TOOLS", ROOT / "tools")).resolve()
SOURCE = ROOT / "test/fixtures/wpo-jit-copy.ben"
CASES = ("warm", "normal", "tail", "mixed", "alias", "wrong-source", "bounds", "scheduled", "gc")
COPY = dict(BENDER_JIT_LOOPS="1", BENDER_JIT_ARRAY_COPY="1")
VERIFY_GC = dict(BENDER_GC_VERIFY="1", BENDER_GC_VERIFY_OLD_HOLDERS="1", BENDER_HEAP_VERIFY="1")
COPY_REPORT = rb"^direct-copy: entries=(\d+) iterations=(\d+)$"
LINKED_REPORT = rb"^direct-linked-copy: entries=(\d+) iterations=(\d+)$"
EXECUTOR_REPORT = rb"^linked-copy-executor: entries=(\d+) ops=(\d+)$"
PLAN = rb"^wpo-jit-copy (\d+) (\d+)$"
HOOK = r"\bbender_native_jit_copy\s*\(\s*f\s*,\s*d\s*,\s*s\s*,\s*(\d+)[uU]?\s*\)"


def counters(pattern, result):
    rows = re.findall(pattern, result.stderr, re.M)
    assert len(rows) <= 1, (pattern, result.stderr)
    return tuple(map(int, rows[0])) if rows else None


def compare(result, expected, label):
    if result.stdout == expected:
        return
    lines = zip_longest(result.stdout.splitlines(keepends=True), expected.splitlines(keepends=True))
    for number, (actual, oracle) in enumerate(lines, 1):
        if actual != oracle:
            raise AssertionError(f"{label}: stdout line {number}: got {actual!r}, VM {oracle!r}")


def check(vm, work):
    # That layout lets build resolve headers and its static archive relative
    # to BENDER_TOOLS while still taking a compiler from another checkout.
    (work / "tools").symlink_to(TOOLS, target_is_directory=True)
    (work / "src").symlink_to(TOOLS.parent / "src", target_is_directory=True)
    (work / "build").symlink_to(vm.parent, target_is_directory=True)
    env = {key: val for key, val in os.environ.items()
           if not key.startswith(("BENDER_", "JANET_")) and key != "WPO_JIT_COPY_EXECUTOR"}
    env.update(BENDER_TOOLS=str(work / "tools"), BENDER_NO_PROFILE="1",
               BENDER_LANES="0", BENDER_NUM_THREADS="1", BENDER_TIMESLICE="0",
               BENDER_QUANTUM_REFILL="0", BENDER_SCHED_FAIRTICK="0", BENDER_JIT_REPORT="1",
               TMPDIR=str(work), XDG_CACHE_HOME=str(work / "cache"))

    def run(*argv, **settings):
        result = subprocess.run(argv, cwd=work, env={**env, **settings},
                                stdin=subprocess.DEVNULL, capture_output=True, timeout=180)
        if result.returncode:
            raise RuntimeError((argv, settings, result.returncode,
                                result.stdout[-2000:], result.stderr.decode(errors="replace")))
        return result

    def build(name, enabled):
        binary = work / name
        # Enable executor counters without the per-site instrumentation
        # that makes this header ineligible for the linked copy handoff.
        result = run(vm, "--aot", SOURCE, "--native", "--native-telemetry", "--no-auto-pgo",
                     "-o", binary, BENDER_WPO_JIT_COPY=str(int(enabled)), BENDER_JIT="off",
                     BENDER_WPO_PGO="1", BENDER_WPO_BUDGET="256", BENDER_WPO_INCREMENTAL="0")
        generated = work / (name + "-native")
        manifest = [line.split(" ", 1) for line in
                    (generated / "native-executors.txt").read_text().splitlines()]
        ids = [ident for ident, fn in manifest if fn == "copy-prefix"]
        assert len(ids) == 1 and ids[0].isdigit(), manifest
        ident = ids[0]
        code = (generated / "native.c").read_text()
        log = result.stdout + b"\n" + result.stderr
        plans = re.findall(PLAN, log, re.M)
        if not enabled:
            assert not plans and "bender_native_jit_copy(" not in code, log
            return binary, ident

        assert len(plans) == 1 and plans[0][0] == ident.encode(), log
        header = plans[0][1].decode()
        assert re.findall(HOOK, code) == [header], (ident, header)
        # Tie the receipt and call to this executor's original header.
        body = code.split(f"BenderNativeStep nx_{ident}(", 1)[1]
        body = body.split(f"static const BenderNativeCode nx_{ident}_code", 1)[0]
        label = re.search(rf"^L{header}:.*\n([\s\S]*?)(?=^L\d+:|\Z)", body, re.M)
        assert label and re.findall(HOOK, label[1]) == [header], (ident, header)
        strip = re.search(rf"\bnxls_nx_{ident}_{header}\w*\(", label[1])
        assert strip and re.search(HOOK, label[1]).end() < strip.start(), (ident, header, label[1])
        # Check the actual compiled branch. An embedding poll override must
        # retain control of each poll, including those inside the batch.
        for flags, expected in (([], [header]), (["-Dbender_native_poll(C)=1"], []),
                                (["-DBENDER_NO_JIT"], [])):
            preprocessed = run(*shlex.split(os.environ.get("CC", "cc")), "-E", "-P",
                               "-I", work / "build", "-I", work / "src/include",
                               *flags, generated / "native.c")
            assert re.findall(HOOK, preprocessed.stdout.decode()) == expected, flags
        return binary, ident

    def run_case(image, case, **settings):
        binary, ident = image
        verify = VERIFY_GC if case in ("scheduled", "gc") else {}
        result = run(binary, case, WPO_JIT_COPY_EXECUTOR=ident, **verify, **settings)
        compare(result, oracle[case], (binary.name, case, settings))
        executor = counters(EXECUTOR_REPORT, result)
        assert executor and min(executor) > 0, (binary.name, case, settings, result.stderr)
        total = counters(COPY_REPORT, result)
        linked = counters(LINKED_REPORT, result)
        assert linked == (total if total and total[0] else None), (case, settings, result.stderr)
        return total

    oracle = {}
    for case in CASES:
        verify = VERIFY_GC if case in ("scheduled", "gc") else {}
        result = run(vm, "--no-jit", SOURCE, case, **verify)
        assert result.stdout and counters(COPY_REPORT, result) is None, (case, result.stderr)
        oracle[case] = result.stdout
    for case in ("normal", "tail", "mixed", "alias", "scheduled"):
        assert b"\n-0x0p+0\n" in oracle[case], case

    off = build("original-wpo", False)
    on = build("linked-copy", True)
    observed = {}
    for case in CASES:
        # Runtime copy is armed in the original image, but its attached
        # executor still owns the loop. The VM JIT cannot count that loop.
        assert run_case(off, case, **COPY) == (0, 0), case
        observed[case] = run_case(on, case, **COPY)
        counts = observed[case]
        assert counts and 0 < counts[0] <= counts[1], (case, counts)

    warm_entries, warm_iterations = observed["warm"]
    iterations = {case: count - warm_iterations for case, (_, count) in observed.items()}
    assert observed["normal"][0] - warm_entries >= 3, observed
    assert 256 < iterations["normal"] <= 1031, observed
    assert 0 < iterations["tail"] <= 37, observed
    assert 0 < iterations["mixed"] < iterations["normal"], observed
    for case in ("alias", "scheduled", "gc"):
        assert iterations[case] > 0, (case, observed)
    for case in ("wrong-source", "bounds"):
        assert observed[case] == observed["warm"], (case, observed)

    controls = (dict(COPY, BENDER_JIT="off"), dict(COPY, BENDER_JIT_LOOPS="0"),
                dict(COPY, BENDER_JIT_ARRAY_COPY="0"))
    for settings in controls:
        assert run_case(on, "normal", **settings) is None, settings
    assert run_case(on, "normal", **COPY, BENDER_JIT_LINKED_COPY="0") == (0, 0)
    for case in ("normal", "mixed", "scheduled", "gc"):
        assert run_case(on, case, **COPY, BENDER_NATIVE_FORCE_DEOPT="1") == (0, 0), case
    print("Linked WPO copy: VM parity and guards passed; direct entries/iterations:", observed)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--vm", type=Path, default=BUILD / "bender")
    args = parser.parse_args()
    with TemporaryDirectory(prefix="wpo-jit-copy-", dir=ROOT.parent) as directory:
        check(args.vm.resolve(), Path(directory))

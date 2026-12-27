"""AI-authored Stage 1 versus Stage 2 qualification; run make test-wpo-stage2."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
FIRST = ROOT / "build/bender"
SECOND = ROOT / "build/bender-stage2"
FIXTURE = "test/fixtures/wpo-stage2.ben"
ENV = {**os.environ, "BENDER_NO_PROFILE": "1", "BENDER_WPO_INCREMENTAL": "0",
       "BENDER_STAGE2_DISABLE": "0", "BENDER_STAGE2_TRACE": "0",
       "BENDER_NATIVE_TVEC": "1", "BENDER_NATIVE_TVEC_REGION": "1"}


def run(exe, *args, cwd=ROOT, **flags):
    result = subprocess.run([exe, *args], cwd=cwd, env={**ENV, **flags},
                            capture_output=True, stdin=subprocess.DEVNULL, timeout=120)
    if result.returncode:
        raise RuntimeError(f"{exe}: {result.returncode}: {result.stderr.decode(errors='replace')}")
    return result.stdout, result.stderr


def counters(stderr):
    values = dict(re.findall(rb"\b(restored|live|entries|ops)=(\d+)", stderr))
    assert len(values) == 4, stderr
    return {k.decode(): int(v) for k, v in values.items()}


def check_embedded(directory):
    # No relative tools, user modules or optimizer source in the copied tree.
    compiler = directory / "compiler"
    shutil.copy2(SECOND, compiler)
    program = """
    (def members (buffer/new-filled 1))
    (buffer/bit-set members 2)
    (def work @{})
    (gccollect)
    (def xs (wpo/stage2-kernel [0 2 3 2] members work))
    (assert (deep= xs @[2 2]))
    (assert (= 4 (work :dom-probes)))
    (print "embedded-ok")
    """
    for disabled in ("0", "1"):
        out, err = run(compiler, "-e", program, cwd=directory, BENDER_TOOLS=str(directory),
                       BENDER_STAGE2_DISABLE=disabled, BENDER_STAGE2_TRACE="1",
                       BENDER_HEAP_VERIFY="1", BENDER_GC_VERIFY="1")
        assert out.strip() == b"embedded-ok"
        stats = counters(err)
        for key in ("restored", "entries", "ops"):
            assert (stats[key] > 0) == (disabled == "0"), stats
        print("embedded", disabled, stats)
    stale = """
    (defn changed [xs members work] (length xs))
    (wpo/stage2-attach changed)
    (assert (= 3 (changed [1 2 3] nil nil)))
    """
    _, err = run(compiler, "-e", stale, cwd=directory, BENDER_STAGE2_TRACE="1")
    stats = counters(err)
    assert not stats["live"] and not stats["ops"], stats


def check_analysis(directory):
    target = directory / "generated"
    reference = None
    for exe, disabled in ((FIRST, "0"), (SECOND, "1"), (SECOND, "0")):
        target.mkdir()
        output = run(exe, "tools/callgraph.ben", FIXTURE, "--emit-native-lib", str(target),
                     BENDER_STAGE2_DISABLE=disabled)
        files = {p.name: p.read_bytes() for p in target.iterdir() if p.is_file()}
        assert files["native.c"]
        if reference is None:
            reference = (output, files)
        else:
            assert output == reference[0], "compiler diagnostics differ"
            assert files == reference[1], "generated native artifacts differ"
        shutil.rmtree(target)
    target.mkdir()
    _, err = run(SECOND, "tools/callgraph.ben", FIXTURE, "--emit-native-lib", str(target),
                 BENDER_STAGE2_TRACE="1")
    stats = counters(err)
    assert all(stats[k] > 0 for k in ("live", "entries", "ops")), stats
    print("live analysis", stats)


def check_aot(directory):
    oracle, _ = run(FIRST, FIXTURE)
    for exe in (FIRST, SECOND):
        output = directory / exe.name
        run(exe, "--aot", FIXTURE, "--native", "--no-auto-pgo", "-o", str(output))
        actual, _ = run(output)
        assert actual == oracle, f"{exe}: AOT differs from VM"


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as tmp:
        directory = Path(tmp)
        check_embedded(directory)
        check_analysis(directory)
        check_aot(directory)
    print("Stage 2: embedded fallback, live execution, artifact and VM parity passed")

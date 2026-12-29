"""AI-authored VM/native differential for opt-in table lookup reuse."""

import os
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "build/bender"
FIXTURE = ROOT / "test/fixtures/wpo-table-reuse.ben"
MODES = ("hit", "loop-once", "light-once", "barrier", "fallback", "callback")
STORES = {"hit": 32, "loop-once": 1, "light-once": 1, "barrier": 1}
PREFIX = b"wpo-table-reuse "
MARKER = PREFIX + b"committed"
GET_ARM = "if (bender_native_table_get_reuse("
PUT_ARM = "bender_native_table_kv_set(bender_unwrap_table(nxds_), nx_reused_, nxkey_, nxval_);"
VERIFY = dict(BENDER_HEAP_VERIFY="1", BENDER_GC_VERIFY="1", BENDER_GC_VERIFY_OLD_HOLDERS="1")


def trace(result, *, with_capacity=False):
    events = [
        line[len(PREFIX):].decode().split()
        for line in result.stderr.splitlines()
        if line.startswith(PREFIX) and line != MARKER
    ]
    return events if with_capacity else [event[:3] for event in events]


def assert_store(result, tier):
    events = trace(result)
    assert len(events) == 2, events
    [[read_tier, read_event, get_pc], [write_tier, write_event, put_pc]] = events
    assert (read_tier, read_event, write_tier, write_event) == (tier, "borrowed", tier, "stored"), events
    assert int(get_pc) < int(put_pc), events
    assert result.stderr.splitlines().count(MARKER) == 1, result.stderr
    return get_pc, put_pc


def check(work):
    env = {key: value for key, value in os.environ.items() if not key.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_PATH=str(ROOT / "lib"), BENDER_JIT="off",
               XDG_CACHE_HOME=str(work / "cache"), BENDER_NUM_THREADS="1")

    def run(*args, **settings):
        result = subprocess.run(args, cwd=ROOT, env=dict(env, **settings), capture_output=True, timeout=180)
        if result.returncode:
            raise RuntimeError(f"{args}: {result.returncode}\n{result.stderr.decode(errors='replace')[-4000:]}")
        return result

    def parity(image, mode, **settings):
        result = run(image, mode, **settings)
        assert result.stdout == expected[mode], (image, mode, result.stdout)
        return result

    expected = {mode: run(CLI, "--no-jit", FIXTURE, mode).stdout for mode in MODES}
    assert expected == {mode: f"{mode} ok\n".encode() for mode in MODES}, expected
    run(CLI, "--no-jit", "-e", "(import ./tools/jit-executor-unit :as unit) "
        "(assert (= :unsupported-configuration ((unit/emit 1 identity) :reason)))",
        BENDER_WPO_TABLE_REUSE="1")

    generated = {}
    for name, switch in (("default", {}), ("off", {"BENDER_WPO_TABLE_REUSE": "0"}),
                         ("on", {"BENDER_WPO_TABLE_REUSE": "1"})):
        image = work / name
        run(CLI, "--aot", FIXTURE, "--native", "--no-auto-pgo", "--no-jit", "--native-telemetry",
            "--ldflags", "-DBENDER_NATIVE_TABLE_REUSE_PROBE -DBENDER_NATIVE_TABLE_REUSE_TEST",
            "-o", image, **switch)
        code = (work / (name + "-native") / "native.c").read_text()
        generated[name] = code
        assert (GET_ARM in code) == (name == "on"), name
        assert (PUT_ARM in code) == (name == "on"), name

        results = {mode: parity(image, mode) for mode in MODES}
        for mode, result in results.items():
            commits = result.stderr.splitlines().count(MARKER)
            assert commits == (STORES.get(mode, 0) if name == "on" else 0), (name, mode, result.stderr)

        if name != "on":
            continue

        for mode, tier in (("loop-once", "loop"), ("light-once", "light")):
            get_pc, put_pc = assert_store(results[mode], tier)
            borrowed = [tier, "borrowed", get_pc]
            forced = parity(image, mode, BENDER_NATIVE_FORCE_DEOPT="1")
            assert trace(forced) == [borrowed, [tier, "force-exit", put_pc]], forced.stderr
            assert MARKER not in forced.stderr, forced.stderr

            pressure = parity(image, mode, BENDER_NATIVE_TABLE_REUSE_TEST_PRESSURE="1")
            assert trace(pressure) == [borrowed, [tier, "gc-exit", put_pc], [tier, "gc-paid", put_pc]], (
                pressure.stderr
            )
            assert MARKER not in pressure.stderr, pressure.stderr

            if tier == "loop":
                callback = results["callback"]
                assert trace(callback) == [borrowed, ["callback-rehashed"], [tier, "resume-empty", put_pc]], (
                    callback.stderr
                )
                before, _, after = trace(callback, with_capacity=True)
                assert int(after[3]) > int(before[3]), callback.stderr
                assert trace(results["hit"]) == [borrowed, [tier, "stored", put_pc]] * STORES["hit"]
            else:
                assert assert_store(parity(image, "barrier", **VERIFY), tier) == (get_pc, put_pc)

    assert generated["default"] == generated["off"], "explicit off changed default native code"
    print("PASS table lookup reuse: boxed loop and light frame, pre-PUT exits, callback resume and verified barrier")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as directory:
        check(Path(directory))

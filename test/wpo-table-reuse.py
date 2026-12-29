"""AI-authored VM/native differential for opt-in table lookup reuse."""

import os
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "build/bender"
FIXTURE = ROOT / "test/fixtures/wpo-table-reuse.ben"
MODES = ("hit", "barrier", "fallback", "callback")
MARKER = b"wpo-table-reuse committed"
GET_ARM = "if (bender_native_table_get_reuse("
PUT_ARM = "bender_native_table_kv_set(bender_unwrap_table(nxds_), nx_reused_, nxkey_, nxval_);"


def check(work):
    env = {key: value for key, value in os.environ.items() if not key.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_PATH=str(ROOT / "lib"), BENDER_JIT="off",
               XDG_CACHE_HOME=str(work / "cache"), BENDER_NUM_THREADS="1")

    def run(*args, **settings):
        result = subprocess.run(args, cwd=ROOT, env=dict(env, **settings), capture_output=True, timeout=180)
        if result.returncode:
            raise RuntimeError(f"{args}: {result.returncode}\n{result.stderr.decode(errors='replace')[-4000:]}")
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
            "--ldflags", "-DBENDER_NATIVE_TABLE_REUSE_PROBE", "-o", image, **switch)
        code = (work / (name + "-native") / "native.c").read_text()
        generated[name] = code
        assert (GET_ARM in code) == (name == "on"), name
        assert (PUT_ARM in code) == (name == "on"), name

        for mode in MODES:
            result = run(image, mode)
            assert result.stdout == expected[mode], (name, mode, result.stdout)
            commits = result.stderr.splitlines().count(MARKER)
            assert (commits > 0) == (name == "on" and mode in ("hit", "barrier")), (
                name, mode, result.stderr
            )
            if commits:
                print(f"{mode}: {commits} reused probes")

        if name == "on":
            for mode in MODES:
                forced = run(image, mode, BENDER_NATIVE_FORCE_DEOPT="1")
                assert forced.stdout == expected[mode] and MARKER not in forced.stderr, mode
                verified = run(image, mode, BENDER_HEAP_VERIFY="1", BENDER_GC_VERIFY="1",
                               BENDER_GC_VERIFY_OLD_HOLDERS="1")
                assert verified.stdout == expected[mode], mode

    assert generated["default"] == generated["off"], "explicit off changed default native code"
    print("PASS table lookup reuse: live stores, fallback, forced exits, heap checks and VM parity")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as directory:
        check(Path(directory))

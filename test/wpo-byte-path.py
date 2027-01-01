"""Exercise a guarded byte path, including a cold arm and aliased input.

AI-authored by OpenAI GPT-6.3 Astra. Run with make NATIVE_EXECUTORS=1 test-wpo-byte-path.
"""
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / "test/fixtures/wpo-byte-path.ben"
CLI = ROOT / "build/bender"


def check(work):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_PATH=str(ROOT / "lib"),
               BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_NATIVE_LOOP_STRIP_LOG="1",
               BENDER_WPO_CALL_ABI="1", BENDER_WPO_GLOBAL_ARRAYS="1", XDG_CACHE_HOME=str(work))

    def run(*argv, **flags):
        r = subprocess.run(argv, cwd=work, env={**env, **flags}, stdin=subprocess.DEVNULL,
                           capture_output=True, timeout=120)
        if r.returncode:
            raise RuntimeError(f"{argv!r}: {r.stderr[-3000:]!r}")
        return r

    oracle = run(CLI, "--no-jit", FIXTURE)
    assert oracle.stdout.endswith(b"ok\n")
    suspended = [s for s in oracle.stdout.splitlines() if s.startswith(b"suspended ")]
    assert len(suspended) == 8 and b"buffer/push-byte" in suspended[-2]
    assert suspended[-1].endswith(b'<cfunction buffer/push-byte> @"abcdef"]')
    for setting in ("0", "1"):
        base = work / ("arm" + setting)
        log = run(CLI, "--aot", FIXTURE, "--native", "--no-jit", "--no-auto-pgo",
                  "-c", "-o", base, BENDER_WPO_GLOBAL_ARRAYS=setting)
        generated = Path(str(base) + "-native")
        code = (generated / "native.c").read_text()
        assert ("/* proven byte source */" in code) == (setting == "1"), log.stderr[-1500:]
        assert ("/* resume omitted loop arm */" in code) == (setting == "1"), log.stderr[-1500:]
        if setting == "0":
            continue
        headers = re.findall(rb"loop-strip strip-comments (\d+)\.\.\d+ admitted", log.stderr + log.stdout)
        assert headers, log.stderr[-1500:]
        header = str(min(map(int, headers))).encode()
        names = (generated / "native-executors.txt").read_bytes()
        inspectors = []
        for fn in (b"inspect-arm", b"inspect-result"):
            num = re.search(rb"^(\d+) " + fn + rb"$", names, re.M)[1]
            start = min(map(int, re.findall(rb"loop-strip " + fn + rb" (\d+)\.\.\d+ admitted",
                                           log.stderr + log.stdout)))
            inspectors.append(rb"loop-strip-probe nxls_nx_" + num + b"_" + str(start).encode()
                              + rb" refused=\d+ exits=([1-9]\d*)")
        ident = re.search(rb"^(\d+) strip-comments$", names, re.M)[1]
        probe = rb"loop-strip-probe nxls_nx_" + ident + b"_" + header + rb" refused=\d+ exits=([1-9]\d*)"
        # Instrument only the byte variant of the outer loop in this test
        # image. Aggregate exits also count the boxed and checked twins.
        name = f"nxls_nx_{ident.decode()}_{header.decode()}_b"
        before, declaration, body = code.partition(f"int32_t {name}(")
        body, end, after = body.partition("#undef NXLS_TICK")
        assert declaration and end and "/* resume omitted loop arm */" in body
        assert "const uint8_t nxls_byte_" in body
        body = body.replace("const uint8_t nxls_byte_", "++byte_reads_; const uint8_t nxls_byte_")
        body = body.replace("/* resume omitted loop arm */", "++arm_exits_;")
        counters = '''#include <stdio.h>
static unsigned long byte_reads_, arm_exits_;
static void __attribute__((destructor)) path_report(void) {
    fprintf(stderr, "byte-reads=%lu arm-exits=%lu\\n", byte_reads_, arm_exits_);
}
'''
        (generated / "native.c").write_text(counters + before + declaration + body + end + after)
        run(*shlex.split(os.environ.get("CC", "cc")), "-std=c99", "-O3", "-fno-fast-math",
            "-ffp-contract=off", "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_NATIVE_LOOP_STRIP_PROBE",
            "-I", ROOT / "build", "-I", ROOT / "src/include", "-I", ROOT / "src/conf",
            base.with_suffix(".c"), generated / "native.c", ROOT / "build/libbender.a",
            *shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -ldl -lpthread")), "-o", base)
        for settings in ({}, {"BENDER_GC_VERIFY": "1", "BENDER_HEAP_VERIFY": "1"},
                         {"BENDER_QUANTUM_REFILL": "0", "BENDER_TIMESLICE": "1"},
                         {"BENDER_NATIVE_FORCE_DEOPT": "1"}):
            result = run(base, **settings)
            assert result.stdout == oracle.stdout, (settings, result.stderr)
            assert bool(re.search(probe, result.stderr)) == ("BENDER_NATIVE_FORCE_DEOPT" not in settings), result.stderr
            reads, exits = map(int, re.search(rb"byte-reads=(\d+) arm-exits=(\d+)", result.stderr).groups())
            if "BENDER_NATIVE_FORCE_DEOPT" in settings:
                assert (reads, exits) == (0, 0)
            elif "BENDER_TIMESLICE" not in settings:
                assert reads > 500 and exits > 0, result.stderr
                assert all(re.search(pattern, result.stderr) for pattern in inspectors), result.stderr
    print("byte paths: native entry, suspended slots, alias, growth, side exit, GC, no refill and deopt passed")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="wpo-byte-path-") as folder:
        check(Path(folder))

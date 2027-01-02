"""Compare bounded helpers, fallback controls and observable caller slots.
Requires ARM64 Clang and ASan/UBSan. AI-authored by OpenAI GPT-6.3 Astra."""
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()
CLI = BUILD / "bender"
MARKER = "/* Bounded unsigned helper loop. */"
POLL = "__atomic_load_n(pending, __ATOMIC_RELAXED)"


def check(work):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_PATH=str(ROOT / "lib"),
               BENDER_NO_PROFILE="1", BENDER_JIT="off", XDG_CACHE_HOME=str(work))

    def run(*args, **settings):
        r = subprocess.run(args, cwd=work, env={**env, **settings}, capture_output=True,
                           stdin=subprocess.DEVNULL, timeout=120)
        if r.returncode or b"registration refused" in r.stderr:
            raise RuntimeError(args, r.returncode, r.stdout[-400:], r.stderr[-1600:])
        return r

    cc = [*shlex.split(os.environ.get("CC", "clang")), "-O3", "-std=c99", "-fno-fast-math",
          "-ffp-contract=off", "-UNDEBUG", "-I", BUILD, "-I", ROOT / "src/include",
          "-I", ROOT / "src/conf", "-I", work]
    libs = [BUILD / "libbender.a", *shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -ldl -lpthread"))]
    normal = "-DBENDER_NATIVE_TELEMETRY=0"
    header = work / "bounded-helpers.h"
    run(CLI, "--no-jit", ROOT / "test/wpo-helper-u32.ben", header, BENDER_WPO_HELPER_U32="1")
    code = header.read_text()
    assert code.count(MARKER) == code.count(POLL) == code.count("if (ok) {") == 3
    header.write_text(code.replace(POLL, "sample(pending)").replace("if (ok) {", "if (ok) { ++entered;"))
    for opts in ([], ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"]):
        run(*cc, normal, *opts, ROOT / "test/c/wpo-helper-u32.c", *libs, "-o", work / "probe")
        print(run(work / "probe", BENDER_NATIVE_EXECUTORS="0").stdout.decode(), end="")

    source = ROOT / "test/fixtures/wpo-helper-u32.ben"
    oracle = run(CLI, "--no-jit", source, BENDER_NATIVE_EXECUTORS="0").stdout
    assert oracle.count(b"observed ") == 91 and oracle.endswith(b"complete\n")
    for mode in ("0", "1"):
        exe = work / ("caller" + mode)
        run(CLI, "--aot", source, "--native", "--no-jit", "--no-auto-pgo", "-c", "-o", exe,
            BENDER_WPO_HELPER_U32=mode)
        path = Path(str(exe) + "-native/native.c")
        text = path.read_text()
        assert text.count(MARKER) == 3 * int(mode)
        if mode == "0":
            run(*cc, normal, "-DBENDER_AOT_NATIVE_INIT", path, exe.with_suffix(".c"), *libs, "-o", exe)
            assert run(exe).stdout == oracle
    run(*cc, normal, "-S", path, "-o", work / "native.s")
    asm = (work / "native.s").read_text()
    assert all(re.search(r"\b" + op + r"\s+w\d+", asm) for op in ("udiv", "msub"))
    assert text.count("*polls = np + (hi") == 3
    path.write_text("""#include <stdio.h>
static unsigned hits;
static void __attribute__((destructor)) report(void) {
    fprintf(stderr, "integer hits %u\\n", hits);
}
""" + text.replace("*polls = np + (hi", "++hits; *polls = np + (hi"))
    for flags in ([normal], [normal, "-DBENDER_HELPER_U32_SCALAR"],
                  [normal, "-DBENDER_NATIVE_RETIRE_CENSUS=1"], ["-DBENDER_NATIVE_TELEMETRY=1"]):
        run(*cc, *flags, "-DBENDER_AOT_NATIVE_INIT", path, exe.with_suffix(".c"), *libs, "-o", exe)
        for cfg in ([{}, dict(BENDER_TIMESLICE="1", BENDER_QUANTUM_REFILL="0"),
                     dict(BENDER_NATIVE_FORCE_DEOPT="1"), dict(BENDER_GC_VERIFY="1", BENDER_HEAP_VERIFY="1")]
                    if flags == [normal] else [{}]):
            r = run(exe, **cfg)
            assert r.stdout == oracle, (flags, cfg, r.stdout[-300:])
            hits = int(re.search(rb"integer hits (\d+)", r.stderr)[1])
            if flags != [normal] or "BENDER_NATIVE_FORCE_DEOPT" in cfg:
                assert hits == 0, (flags, cfg, hits)
            elif not cfg:
                assert hits > 0
                print(hits, "bounded helper calls")
    print("PASS bounded helpers: VM, suspension, resume, GC, no refill, deopt and controls")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="helper-u32-", dir=BUILD) as folder:
        check(Path(folder))

"""Replay guarded byte runs against the scalar emitter and parked VM frames.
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
SOURCE = ROOT / "test/fixtures/wpo-byte-strides.ben"


def check(work):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_PATH=str(ROOT / "lib"),
               BENDER_NO_PROFILE="1", BENDER_JIT="off", XDG_CACHE_HOME=str(work),
               BENDER_WPO_CALL_ABI="1", BENDER_WPO_NEST="1")

    def run(*args, **settings):
        r = subprocess.run(args, cwd=work, env={**env, **settings}, capture_output=True,
                           stdin=subprocess.DEVNULL, timeout=120)
        if r.returncode:
            raise RuntimeError(args, r.returncode, r.stdout[-250:], r.stderr[-1900:])
        return r

    cc = [*shlex.split(os.environ.get("CC", "clang")), "-O3", "-std=c99", "-fno-fast-math",
          "-ffp-contract=off", "-UNDEBUG", "-I", BUILD, "-I", ROOT / "src/include",
          "-I", ROOT / "src/conf", "-iquote", ROOT / "src/core", "-I", work]
    libs = [BUILD / "libbender.a", *shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -ldl -lpthread"))]
    normal = "-DBENDER_NATIVE_TELEMETRY=0"
    oracle = run(CLI, "--no-jit", SOURCE, BENDER_NATIVE_EXECUTORS="0").stdout
    assert oracle.count(b"observed ") == 88 and oracle.endswith(b"complete\n")
    for setting in ("0", "1"):
        exe = work / ("test" + setting)
        run(CLI, "--aot", SOURCE, "--native", "--no-jit", "--no-auto-pgo", "-c", "-o", exe,
            BENDER_WPO_BYTE_STRIDES=setting)
        path = Path(str(exe) + "-native/native.c")
        code = path.read_text()
        assert code.count("Reserved strided byte stores") == 3 * int(setting)
        assert code.count("Reserved byte comparison misses") == 3 * int(setting)
        if setting == "0":
            scalar = code
            run(*cc, normal, "-DBENDER_AOT_NATIVE_INIT", path, exe.with_suffix(".c"), *libs, "-o", exe)
            assert run(exe).stdout == oracle
    names = (path.parent / "native-executors.txt").read_text()
    refs, defines = [], []
    for fn, kind, h in [("stripes", "FILL", 1), ("mark", "NEST", 2), ("probe", "SCAN", 2),
                        ("lookup", "LOOKUP", 2)]:
        number = re.search(rf"^(\d+) {fn}$", names, re.M)[1]
        name = f"nxls_nx_{number}_{h}_b"
        start = scalar.index("static __attribute__((noinline)) NXLS_STRICT_FP int32_t " + name + "(")
        stop = scalar.index("\n}", scalar.index("#undef NXLS_TICK", start)) + 2
        refs.append(scalar[start:stop].replace(name + "(", name + "_ref("))
        defines += ["-D" + kind + "=" + name, "-DREF_" + kind + "=" + name + "_ref"]
    run(*cc, normal, "-S", path, "-o", work / "native.s")
    asm = (work / "native.s").read_text()
    assert all(re.search(r"\b" + op + r"\b", asm) for op in ("cmeq", "shrn", "strb"))
    code = code.replace("nxls_done_ += visits;", "fills += visits; nxls_done_ += visits;")
    code = code.replace("if (at != pos) {", "if (at != pos) { misses += (unsigned)(at - pos);")
    (work / "stride-probe.c").write_text("\n".join([code, *refs]))
    for flags in ([], ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"]):
        probe = work / ("checked" if flags else "raw")
        run(*cc, normal, *defines, *flags, ROOT / "test/c/wpo-byte-strides.c", *libs, "-o", probe)
        print(run(probe, BENDER_QUANTUM_REFILL="0").stdout.decode(), end="")
    path.write_text("""#include <stdio.h>
static unsigned fills, misses;
static void __attribute__((destructor)) report(void) {
    fprintf(stderr, "strides %u misses %u\\n", fills, misses);
}
""" + code)
    baseline = None
    for flags in ([normal], [normal, "-DBENDER_BYTE_STRIDES_NO_FILL"], [normal, "-DBENDER_BYTE_STRIDES_NO_SCAN"],
                  [normal, "-DBENDER_BYTE_STRIDES_SCALAR"], [normal, "-DBENDER_NATIVE_RETIRE_CENSUS=1"],
                  ["-DBENDER_NATIVE_TELEMETRY=1"]):
        run(*cc, *flags, "-DBENDER_AOT_NATIVE_INIT", path, exe.with_suffix(".c"), *libs, "-o", exe)
        for settings in ([{}, dict(BENDER_QUANTUM_REFILL="0", BENDER_TIMESLICE="1"),
                          dict(BENDER_NATIVE_FORCE_DEOPT="1"), dict(BENDER_HEAP_VERIFY="1", BENDER_GC_VERIFY="1")]
                         if flags == [normal] else [{}]):
            r = run(exe, **settings)
            assert r.stdout == oracle, (flags, settings, r.stderr[-400:])
            a, b = map(int, re.search(rb"strides (\d+) misses (\d+)", r.stderr).groups())
            if not settings:
                if flags == [normal]:
                    assert a and b
                    baseline = a, b
                elif flags[-1].endswith("NO_FILL"):
                    assert (a, b) == (0, baseline[1])
                elif flags[-1].endswith("NO_SCAN"):
                    assert (a, b) == (baseline[0], 0)
                else:
                    assert (a, b) == (0, 0)
                print(flags[-1], a, "stores,", b, "misses")
    print("PASS byte strides: VM, suspension, resume, GC, no refill, deopt and controls")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="byte-strides-", dir=BUILD) as folder:
        check(Path(folder))

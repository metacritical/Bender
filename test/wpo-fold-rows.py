"""Compare the emitted row pair with each original ordered strip and the VM.
ARM64 Clang, Python 3. AI-authored by OpenAI GPT-6.3 Astra."""
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()
CLI = BUILD / "bender"
SOURCE = ROOT / "test/fixtures/wpo-fold-differences.ben"
MARK = "/* Independent ordered rows:"
COMMIT = "nxls_it_ = 1; nxls_cap_ = required;"
CHECK = "bender_native_view_room(&nxls_view_, required)"


def check(work):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_PATH=str(ROOT / "lib"),
               BENDER_NO_PROFILE="1", BENDER_JIT="off", XDG_CACHE_HOME=str(work))
    for name in ("GLOBAL_ARRAYS", "ORDERED_FOLDS", "CALL_ABI"):
        env["BENDER_WPO_" + name] = "1"

    def run(*args, **settings):
        result = subprocess.run(args, env={**env, **settings}, cwd=work, capture_output=True,
                                stdin=subprocess.DEVNULL, timeout=90)
        if result.returncode:
            raise RuntimeError(args, result.returncode, result.stderr[-2500:])
        return result

    units = []
    for diff, rows, pairs in ("000", "010", "110", "111"):
        base = work / ("test" + diff + rows + pairs)
        run(CLI, "--aot", SOURCE, "--native", "--no-jit", "--no-auto-pgo", "-c", "-o", base,
            BENDER_WPO_FOLD_DIFFERENCES=diff, BENDER_WPO_FOLD_ROWS=rows, BENDER_WPO_FOLD_PAIRS=pairs)
        path = Path(str(base) + "-native/native.c")
        code = path.read_text()
        assert code.count(MARK) == 2 * int(diff) * int(rows)
        assert code.count("Paired polynomial products") == 2 * int(pairs)
        units.append(code)
    assert units[0] == units[1]
    cc = [*shlex.split(os.environ.get("CC", "clang")), "-O3", "-std=c99", "-fno-fast-math",
          "-ffp-contract=off", "-UNDEBUG", "-I", BUILD, "-I", ROOT / "src/include",
          "-I", ROOT / "src/conf", "-iquote", ROOT / "src/core", "-I", work]
    libs = [BUILD / "libbender.a", *shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -ldl -lpthread"))]
    refs = []
    names = []
    for section in code.split("/* General unboxed loop strip"):
        if MARK not in section:
            continue
        name = re.search(r"int32_t (nxls_nx_\d+_\d+)\(", section)[1]
        names.append(name)
        start = units[0].index("static __attribute__((noinline)) NXLS_STRICT_FP int32_t " + name + "(")
        stop = units[0].index("\n}", units[0].index("#undef NXLS_TICK", start)) + 2
        ref = units[0][start:stop].replace(name + "(", name + "_ref(")
        # A persistent interrupt must reach the original strip's next real
        # poll even if first detected late in a speculative pair.
        marker = "/* Ordered numeric fold:"
        assert ref.count(marker) == 1
        refs.append(ref.replace(marker, "if (keep_interrupt) *nxls_view_.auto_suspend = 1;\n" + marker))
    assert len(refs) == 2 and code.count(CHECK) == 6 and code.count(COMMIT) == 2
    fixture = "(do " + SOURCE.read_text().split("(defn exercise")[0] + " [rows cols])"
    for i, unit in enumerate(units[2:]):
        assert unit.count(MARK) == 2
        probe = unit.replace(COMMIT, "++committed; " + COMMIT).replace(CHECK, "check_room(&nxls_view_, required)")
        probe = probe.replace("uint64_t saved_status;", "uint64_t saved_status; ++attempts;")
        probe = probe.replace(':: "r"(saved_status) : "memory");',
                              ':: "r"(saved_status) : "memory"); restored(saved_status);')
        (work / "rows-probe.c").write_text("\n".join([probe, *refs]))
        binary = work / f"replay{i}"
        run(*cc, "-DBENDER_NATIVE_TELEMETRY=0", "-DROW_STRIPS=" + ",".join(names),
            "-DROW_REFS=" + ",".join(n + "_ref" for n in names),
            ROOT / "test/c/wpo-fold-rows.c", *libs, "-o", binary)
        print(run(binary, fixture, BENDER_QUANTUM_REFILL="0").stdout.decode(), end="")
    run(*cc, "-DBENDER_NATIVE_TELEMETRY=0", "-S", path, "-o", work / "rows.s")
    asm = (work / "rows.s").read_text()
    for op in ("fdiv", "fmul", "fadd"):
        assert re.search(r"\b" + op + r"(\.2d|\s+v\d+\.2d)", asm)
    assert not re.search(r"\bf(n?m(add|sub)|ml[as])\b", asm)
    # Commit probes need a separately instrumented runtime. Check their
    # preprocessed unit and link the full-barrier control below.
    probe = run(*cc, "-DBENDER_NATIVE_TELEMETRY=0", "-DBENDER_NATIVE_COMMIT_PROBE=1", "-E", path)
    assert b"RowPair" not in probe.stdout and probe.stdout.count(b"bender_native_array_put_fast_probe(") > 1
    oracle = run(CLI, "--no-jit", SOURCE).stdout
    assert oracle.count(b"<function pause>") == 38
    path.write_text("""#include <stdio.h>
static unsigned long row_hits;
static void __attribute__((destructor)) report(void) { fprintf(stderr, "rows %lu\\n", row_hits); }
""" + code.replace(COMMIT, "++row_hits; " + COMMIT))
    for flags in ([], ["-DBENDER_FOLD_SCALAR"], ["-DBENDER_NATIVE_RETIRE_CENSUS=1"],
                  ["-DBENDER_NATIVE_TELEMETRY=1"], ["-DBENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE=1"]):
        telemetry = [] if "-DBENDER_NATIVE_TELEMETRY=1" in flags else ["-DBENDER_NATIVE_TELEMETRY=0"]
        run(*cc, "-DBENDER_AOT_NATIVE_INIT", *telemetry, *flags,
            path, base.with_suffix(".c"), *libs, "-o", base)
        for cfg in ([{}] if flags else [{}, dict(BENDER_TIMESLICE="1", BENDER_QUANTUM_REFILL="0"),
                                        dict(BENDER_GC_VERIFY="1", BENDER_HEAP_VERIFY="1"),
                                        dict(BENDER_NATIVE_FORCE_DEOPT="1")]):
            result = run(base, **cfg)
            assert result.stdout == oracle
            hits = int(re.search(rb"rows (\d+)", result.stderr)[1])
            if flags or "BENDER_NATIVE_FORCE_DEOPT" in cfg:
                assert hits == 0
            elif not cfg:
                assert hits > 0
                print("committed pairs in suspended fixtures:", hits)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="fold-rows-") as tmp:
        check(Path(tmp))

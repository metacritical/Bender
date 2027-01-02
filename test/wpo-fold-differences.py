"""Replay generated ordered folds against the ordinary loop and the VM.
AI-authored by OpenAI GPT-6.3 Astra. Requires native ARM64 Clang."""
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
MARK = "/* Exact polynomial differences, scaled by two. */"
PAIRS = "/* Paired polynomial products, ordered additions. */"
ORDERED = "/* Ordered numeric fold: reserve the scalar tail. */"
COUNTERS = """
#include <stdio.h>
#include <stdlib.h>
static unsigned long hits[2];
static void __attribute__((destructor)) report(void) {
    fprintf(stderr, "batches %lu %lu\\n", hits[0], hits[1]);
}
"""


def fragments(code):
    parts = code.split(ORDERED)
    assert len(parts) == 3
    return [part.split("\n}\n#endif", 1)[0] + "\n}" for part in parts[1:]]


def replay(run, cc, libs, work, original, optimized):
    # The fixture uses the same slots in both orders. Compile its actual
    # arithmetic helpers and both versions of each prefix into the probe.
    helpers = re.findall(r"double nxls_pkern_\d+\(double p0_.*?return 0\.0; }",
                         optimized, re.S)
    assert len(helpers) == 2
    for i, (base, batch) in enumerate(zip(fragments(original), fragments(optimized))):
        assert batch.endswith("} else\n" + base.strip())
        assert "nxls_d6_ +=" in base and "nxls_e1_[j]" in base
        assert "nxls_done_ + 14 <=" in base
        (work / f"base{i}.h").write_text(base)
        (work / f"batch{i}.h").write_text(batch.replace("count &= ~3;", "++hits; count &= ~3;"))
    (work / "helpers.h").write_text("\n".join(helpers))
    probe = work / "replay"
    run(*cc, "-I", work, ROOT / "test/c/wpo-fold-differences.c", BUILD / "libbender.a", *libs, "-o", probe)
    print(run(probe).stdout.decode().strip())


def check(work):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_PATH=str(ROOT / "lib"),
               BENDER_NO_PROFILE="1", BENDER_JIT="off", XDG_CACHE_HOME=str(work))
    for name in ("GLOBAL_ARRAYS", "ORDERED_FOLDS", "CALL_ABI"):
        env["BENDER_WPO_" + name] = "1"

    def run(*args, **options):
        res = subprocess.run(args, cwd=work, env={**env, **options},
                             capture_output=True, stdin=subprocess.DEVNULL, timeout=90)
        if res.returncode:
            raise RuntimeError(args, res.returncode, res.stderr[-2000:])
        return res

    units = []
    for switch, pairs in (("0", "0"), ("0", "1"), ("1", "0"), ("1", "1")):
        base = work / ("fold" + switch + pairs)
        run(CLI, "--aot", SOURCE, "--native", "--no-jit", "--no-auto-pgo", "-c", "-o", base,
            BENDER_WPO_FOLD_DIFFERENCES=switch, BENDER_WPO_FOLD_PAIRS=pairs)
        path = Path(str(base) + "-native/native.c")
        code = path.read_text()
        assert code.count(MARK) == 2 * int(switch) and code.count(ORDERED) == 2
        assert code.count(PAIRS) == 2 * int(switch) * int(pairs)
        units.append(code)
    assert units[0] == units[1]
    cc = [*shlex.split(os.environ.get("CC", "clang")), "-O3", "-std=c99", "-fno-fast-math",
          "-ffp-contract=off", "-I", BUILD, "-I", ROOT / "src/include", "-I", ROOT / "src/conf"]
    libs = shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -ldl -lpthread"))
    replay(run, cc, libs, work, units[0], units[2])
    replay(run, cc, libs, work, units[0], units[3])
    replay(run, [*cc, "-DBENDER_FOLD_SCALAR"], libs, work, units[0], units[3])
    cc.append("-DBENDER_AOT_NATIVE_INIT")
    run(*cc, "-DBENDER_NATIVE_TELEMETRY=0", "-S", path, "-o", work / "fold.s")
    asm = (work / "fold.s").read_text()
    assert "fdiv.2d" in asm and "fmul.2d" in asm
    assert not re.search(r"\bf(n?m(add|sub)|ml[as])\b", asm)
    for i in range(2):
        code = code.replace("count &= ~3;", f"++hits[{i}]; count &= ~3 /* checked */;", 1)
    path.write_text(COUNTERS + code)
    oracle = run(CLI, "--no-jit", SOURCE).stdout
    assert oracle.count(b"<function pause>") == 38
    modes = [{}, dict(BENDER_TIMESLICE="1", BENDER_QUANTUM_REFILL="0"),
             dict(BENDER_HEAP_VERIFY="1", BENDER_GC_VERIFY="1"), dict(BENDER_NATIVE_FORCE_DEOPT="1")]
    for flags in (["-DBENDER_NATIVE_TELEMETRY=0"], ["-DBENDER_NATIVE_TELEMETRY=1"],
                  ["-DBENDER_NATIVE_TELEMETRY=0", "-DBENDER_NATIVE_RETIRE_CENSUS=1"]):
        run(*cc, *flags, path, base.with_suffix(".c"), BUILD / "libbender.a", *libs, "-o", base)
        enabled = flags == ["-DBENDER_NATIVE_TELEMETRY=0"]
        for mode in modes if enabled else [{}]:
            res = run(base, **mode)
            assert res.stdout == oracle, (flags, mode)
            counts = list(map(int, re.search(rb"batches (\d+) (\d+)", res.stderr).groups()))
            if not enabled or "BENDER_NATIVE_FORCE_DEOPT" in mode:
                assert not any(counts)
            elif not mode:
                assert all(counts)
                print("batches:", *counts)
    print("ordered products: binary64 results, poll charges, FP flags, suspended slots and fallback passed")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="fold-differences-") as tmp:
        check(Path(tmp))

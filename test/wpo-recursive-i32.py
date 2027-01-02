"""Compare checked recursive children, scalar controls and parked VM frames.
Needs ARM64 Clang and ASan/UBSan. AI-authored by OpenAI GPT-6.3 Astra."""
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()
CLI = BUILD / "bender"
MARKER = "/* Exact recursive integer children: "
SAMPLE = "__atomic_load_n(suspend, __ATOMIC_RELAXED)"


def check_asm(asm, tag, calls):
    # Clang may share the argument setup and tail-branch through an
    # out-of-line fragment. Follow it and count each incoming call.
    symbol = tag + "_ichild"
    body = asm.split(symbol + ":", 1)[1].split(".cfi_endproc", 1)[0]
    parts = [body]
    edges = 0
    for dest in re.findall(r"\bbl\s+_?(\w+)", body):
        if dest == symbol:
            edges += 1
        elif dest.startswith("OUTLINED_FUNCTION_"):
            fragment = asm.split(dest + ":", 1)[1].split(".cfi_endproc", 1)[0]
            parts.append(fragment)
            edges += len(re.findall(rf"\bbl?\s+_?{symbol}\b", fragment))
    assert edges == calls, (tag, edges, calls)
    assert not re.search(r"\b(fcvt\w*|scvtf|ucvtf|fadd|fsub|fcmp)\b", "\n".join(parts))


def check(work):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(BENDER_TOOLS=str(ROOT / "tools"), BENDER_PATH=str(ROOT / "lib"),
               BENDER_NO_PROFILE="1", BENDER_JIT="off", XDG_CACHE_HOME=str(work),
               BENDER_WPO_RECURSIVE="1")

    def run(*args, **settings):
        r = subprocess.run(args, env={**env, **settings}, cwd=work,
                           capture_output=True, stdin=subprocess.DEVNULL, timeout=120)
        if r.returncode or b"registration refused" in r.stderr:
            raise RuntimeError(args, r.returncode, r.stdout[-500:], r.stderr[-2400:])
        return r

    cc = [*shlex.split(os.environ.get("CC", "clang")), "-O3", "-std=c99", "-fno-fast-math",
          "-ffp-contract=off", "-UNDEBUG", "-I", BUILD, "-I", ROOT / "src/include",
          "-I", ROOT / "src/conf", "-I", work]
    libs = [BUILD / "libbender.a", *shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -ldl -lpthread"))]
    normal = "-DBENDER_NATIVE_TELEMETRY=0"
    header = []
    for name, functions, parked in [
        ("wpo-recursive-i32", {"branch": 2, "repeated": 2, "subtract": 2}, b"parked branch"),
        ("recursive-count-recovery", {"tak": 4}, b"parked Tak PCs"),
    ]:
        source = ROOT / "test/fixtures" / (name + ".ben")
        oracles = {}
        for timeslice in ("", "1", "0"):
            settings = dict(BENDER_TIMESLICE=timeslice, BENDER_QUANTUM_REFILL="0") if timeslice else {}
            data = run(CLI, "--no-jit", source, BENDER_NATIVE_EXECUTORS="0", **settings).stdout
            assert parked in data, (name, data[-500:])
            oracles[timeslice] = (settings, data)
        if "branch" in functions:
            data = oracles[""][1]
            assert b"-0x0p+0" in data and b"inf nan" in data and b"nan nan" in data
            assert b"<function branch>" in data and b"resumed after collection" in data
        for mode in ("base", "integer", "fp"):
            target = work / (name + "-" + mode)
            log = run(CLI, "--aot", source, "--native", "--no-jit", "--no-auto-pgo", "-c", "-o", target,
                      BENDER_WPO_RECURSIVE_I32=str(int(mode != "base")),
                      BENDER_NATIVE_RECURSIVE_FP_COUNT=str(int(mode == "fp"))).stdout.decode()
            path = Path(str(target) + "-native/native.c")
            text = path.read_text()
            assert text.count(MARKER) == (0 if mode == "base" else len(functions))
            if mode == "integer":
                run(*cc, normal, "-S", path, "-o", work / "native.s")
                asm = (work / "native.s").read_text()
                for fn, polls in functions.items():
                    tag = "nr" + re.search(rf"^recursive-native (\d+) {fn}$", log, re.M)[1]
                    part = text.split(MARKER + tag + " */", 1)[1].split("/* End exact", 1)[0]
                    assert part.count(SAMPLE) == polls
                    check_asm(asm, tag, part.count("child = " + tag + "_ichild("))
                    part = part.replace(tag + "_", ("choose" if fn == "tak" else fn) + "_")
                    header.append(part.replace(SAMPLE, "sample(suspend)"))
            # Counters are confined to this linked diagnostic. Count complete
            # commits and inner debit separately to rule out leaf-only entry.
            if mode != "base":
                text = """#include <stdio.h>
static unsigned hits, debit;
static void __attribute__((destructor)) report(void) {
    fprintf(stderr, "recursive hits %u debit %u\\n", hits, debit);
}
""" + text.replace("if (trial.left >= 0) {", "if (trial.left >= 0) { ++hits; debit += budget - trial.left;")
                path.write_text(text)
            modes = [[normal]]
            active = ([normal], [normal, "-DBENDER_RECURSIVE_I32_NO_PEEL"])
            if mode == "integer":
                modes += [active[1], [normal, "-DBENDER_RECURSIVE_I32_SCALAR"],
                          [normal, "-DBENDER_NATIVE_RETIRE_CENSUS=1"], ["-DBENDER_NATIVE_TELEMETRY=1"]]
            for flags in modes:
                run(*cc, "-DBENDER_AOT_NATIVE_INIT", *flags, path, target.with_suffix(".c"), *libs, "-o", target)
                variants = list(oracles.values()) if flags == [normal] else [oracles[""]]
                if mode == "integer" and flags == [normal]:
                    variants += [(settings, oracles[""][1]) for settings in
                                 [dict(BENDER_NATIVE_FORCE_DEOPT="1"), dict(BENDER_GC_VERIFY="1", BENDER_HEAP_VERIFY="1")]]
                for settings, expected in variants:
                    r = run(target, **settings)
                    assert r.stdout == expected, (name, mode, flags, settings, r.stdout[-500:], expected[-500:])
                    if mode == "base":
                        continue
                    hits, debit = map(int, re.search(rb"recursive hits (\d+) debit (\d+)", r.stderr).groups())
                    if flags not in active or "BENDER_NATIVE_FORCE_DEOPT" in settings:
                        assert (hits, debit) == (0, 0)
                    elif not settings:
                        assert hits and debit > 1000, (name, mode, flags, hits, debit)
                        print(name, mode, flags[-1], hits, "commits,", debit, "inner polls")
        print("PASS", name, "VM, parked frames, stack overflow, GC, resume, deopt and controls")
    (work / "integer-children.h").write_text("\n".join(header))
    for flags in ([], ["-DBENDER_RECURSIVE_I32_NO_PEEL"],
                  ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"]):
        run(*cc, *flags, ROOT / "test/c/wpo-recursive-i32.c", "-o", work / "probe")
        print(run(work / "probe").stdout.decode(), end="")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="recursive-i32-", dir=BUILD) as temp:
        check(Path(temp))

"""Qualify generated table-hit CALLs in linked images and at the VM boundary.

AI-authored by OpenAI GPT-6.2 Sol Fast.

After a clean build, run `make NATIVE_EXECUTORS=1 test-wpo-table-direct` on
AArch64 or x86-64 macOS/Linux. The direct differential needs the standard
telemetry-enabled runtime with generational GC and interpreter polling,
without native commit hooks. To use a prebuilt matching CLI,
headers and archive, run `python3 -B test/wpo-table-direct.py` from the root.
WPO_MACHINE_BUILD, BENDER_TOOLS, CC and WPO_MACHINE_CLIBS select the build
directory, generator sources, host C compiler and link libraries.
"""

import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
REGRESSION = ROOT / "test/suite-wpo-table-hit.ben"
DIRECT = ROOT / "test/fixtures/wpo-table-direct.ben"
MARKER = "/* WPO table hit region */"
PROBE = re.compile(rb"wpo-table-hit commits=([1-9][0-9]*)")
REGISTRATION = re.compile(rb"native_init: registered [1-9][0-9]* wrappers")
FIXTURE_HITS = {
    "add": (1, 32),
    "subtract": (1, 17),
    "miss": (0, 0),
    "prototype": (0, 0),
    "weak": (0, 0),
    "gc": (0, 16),
    "numeric": (1, 2),
    "callback": (0, 0),
}
VERIFY_GC = dict(BENDER_HEAP_VERIFY="1", BENDER_GC_VERIFY="1", BENDER_GC_VERIFY_OLD_HOLDERS="1")


def direct_defines(generated):
    native = (generated / "native.c").read_text()
    names = {name: ident for ident, name in
             (line.split(" ", 1) for line in
              (generated / "native-executors.txt").read_text().splitlines())}
    defines = []
    for operation in ("ADD", "SUB"):
        leaf = f"table-direct-{operation.lower()}"
        caller = f"{leaf}-caller"
        if caller not in names or leaf not in names:
            raise RuntimeError(f"missing generated caller or leaf for {operation}")
        ident = names[caller]
        symbol = f"nx_{ident}"
        _, start, body = native.partition(f"static BenderNativeStep {symbol}(")
        body, end, _ = body.partition(f"static const BenderNativeCode {symbol}_code =")
        _, _, hit = body.partition(MARKER)
        probe = re.findall(rf"\+\+(nx_table_hit_{ident}_(\d+));", hit)
        if (not start or not end or body.count(MARKER) != 1 or len(probe) != 1
                or f"nf_code_{names[leaf]}()" not in hit or f"NXH_F{operation}(" not in hit):
            raise RuntimeError(f"{caller}: missing generated table-hit branch, target, or probe")
        counter, pc = probe[0]
        defines += [f"-D{operation}_CALLER={symbol}_code", f"-D{operation}_LEAF=nx_{names[leaf]}_code",
                    f"-D{operation}_PROBE={counter}", f"-D{operation}_CALL_PC={pc}"]
    if native.count(MARKER) != 2:
        raise RuntimeError("expected exactly two table-hit branches in the direct fixture")
    return defines


def linked_counts(result, oracle, sites, label, probe=PROBE):
    lines = result.stderr.splitlines(keepends=True)
    if lines and REGISTRATION.fullmatch(lines[0].rstrip(b"\r\n")):
        lines.pop(0)
    counters, program_errors = [], []
    for line in lines:
        match = probe.fullmatch(line.rstrip(b"\r\n"))
        if match:
            counters.append(int(match[1]))
        else:
            program_errors.append(line)
    if (result.stdout, b"".join(program_errors)) != (oracle.stdout, oracle.stderr):
        raise RuntimeError(f"{label}: program output differs from VM: "
                           f"{result.stdout!r}, {b''.join(program_errors)!r}")
    if len(counters) > sites:
        raise RuntimeError(f"{label}: saw {len(counters)} probes for {sites} sites")
    return sum(counters)


def qualify(work):
    build = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()
    tools = Path(os.environ.get("BENDER_TOOLS", ROOT / "tools")).resolve()
    cli = build / "bender"
    archive = build / "libbender.a"
    source = build.parent / "src"
    if not (source / "core/state.h").is_file():
        source = ROOT / "src"
    cc = shlex.split(os.environ.get("CC", "cc"))
    libs = ["-lm", "-lpthread", "-ldl"]
    if sys.platform == "darwin":
        for framework in ("Metal", "Foundation", "MetalPerformanceShaders",
                          "MetalPerformanceShadersGraph", "IOSurface"):
            libs += ["-framework", framework]
    libs = shlex.split(os.environ.get("WPO_MACHINE_CLIBS", shlex.join(libs)))
    cache = work / "cache"
    cache.mkdir()
    env = {key: value for key, value in os.environ.items()
           if not key.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(
        LC_ALL="C", XDG_CACHE_HOME=str(cache), TMPDIR=str(work),
        BENDER_TOOLS=str(tools), BENDER_PATH=str(ROOT / "lib"), BENDER_NO_PROFILE="1",
        BENDER_JIT="off", BENDER_NUM_THREADS="1", BENDER_TIMESLICE="0",
        BENDER_QUANTUM_REFILL="0", BENDER_SHARED_STACKS="0", BENDER_WPO_INCREMENTAL="0",
    )

    def run(*argv, **settings):
        result = subprocess.run(argv, cwd=work, env={**env, **settings}, capture_output=True,
                                stdin=subprocess.DEVNULL, timeout=240)
        if result.returncode:
            raise RuntimeError(f"{argv[0]} exited {result.returncode}\n"
                               f"{result.stdout[-4000:]!r}\n{result.stderr[-6000:]!r}")
        return result

    def generate(label, fixture, **settings):
        image = work / label
        run(cli, "--aot", fixture, "--native", "--no-auto-pgo", "--no-jit", "-c",
            "-o", image, BENDER_NATIVE_EXECUTORS="1", **settings)
        return image, work / f"{label}-native"

    cflags = ("-std=c99", "-O3", "-fwrapv", "-fno-fast-math", "-fno-math-errno",
              "-fno-trapping-math", "-ffp-contract=off", "-DBENDER_NATIVE_TELEMETRY=0",
              "-DBENDER_NATIVE_LOOP_STRIPS=0", "-DBENDER_WPO_TABLE_HIT_PROBE",
              "-I", build, "-I", source / "include", "-I", source / "conf")
    # Use the general regression's static WPO configuration for both linked
    # images; only the table-hit switch differs.
    linked_settings = dict.fromkeys(
        ("BENDER_WPO_TVEC_BOUNDS", "BENDER_WPO_NEST", "BENDER_WPO_DIRECT",
         "BENDER_WPO_STATE", "BENDER_WPO_UNBOXED", "BENDER_WPO_RECURSIVE",
         "BENDER_WPO_SCALAR", "BENDER_WPO_SPEC", "BENDER_WPO_PGO", "BENDER_WPO_TABLE_REUSE"), "1")
    linked_settings["BENDER_WPO_BUDGET"] = "64"
    linked = {}
    for label, hit in (("reuse", "0"), ("hit", "1")):
        image, generated = generate(label, REGRESSION, **linked_settings, BENDER_WPO_TABLE_HIT=hit)
        native = generated / "native.c"
        sites = native.read_text().count(MARKER)
        if bool(sites) != (hit == "1"):
            raise RuntimeError(f"{label}: unexpected table-hit branch count {sites}")
        run(*cc, *cflags, "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_AOT_TRAINED=1",
            image.with_suffix(".c"), native, archive, *libs, "-o", image)
        linked[label] = (image, sites)

    for case, bounds in FIXTURE_HITS.items():
        settings = VERIFY_GC if case == "gc" else {}
        oracle = run(cli, "--no-jit", REGRESSION, case, **settings)
        if oracle.stdout != f"{case} ok\n".encode() or oracle.stderr:
            raise RuntimeError(f"VM/{case}: unexpected fixture output {oracle.stdout!r}, {oracle.stderr!r}")
        for label in ("reuse", "hit", "forced"):
            image, sites = linked["hit" if label == "forced" else label]
            mode = {**settings, "BENDER_NATIVE_FORCE_DEOPT": "1"} if label == "forced" else settings
            result = run(image, case, **mode)
            commits = linked_counts(result, oracle, sites, f"{label}/{case}")
            minimum, maximum = bounds if label == "hit" else (0, 0)
            if not minimum <= commits <= maximum:
                raise RuntimeError(f"{label}/{case}: {commits} commits outside [{minimum}, {maximum}]")
    print(f"linked: {len(FIXTURE_HITS)} cases matched VM with reuse, table-hit, and forced deopt", flush=True)

    # Use separate probe builds to count only the two-call fusion, never
    # ordinary table hits. AI-authored by OpenAI GPT-6.3 Astra.
    fixture = ROOT / "test/fixtures/wpo-slice-hit.ben"
    slice_probe = re.compile(rb"wpo-slice-hit commits=([1-9][0-9]*)")
    for enabled, batch in (("0", "1"), ("1", "0"), ("1", "1")):
        image, generated = generate("slice" + enabled + batch, fixture, **linked_settings,
                                     BENDER_WPO_TABLE_HIT="1", BENDER_WPO_SLICE_HIT=enabled,
                                     BENDER_WPO_SLICE_BATCH=batch)
        native = generated / "native.c"
        sites = native.read_text().count("/* WPO borrowed slice */")
        if sites != 3 * int(enabled):
            raise RuntimeError(f"slice {enabled}: expected {3 * int(enabled)} sites, got {sites}")
        if not sites:
            continue
        # Verify the per-allocation limit and the final string's identity
        # directly in the linked executor. AI-authored by OpenAI GPT-6.3 Astra.
        code = native.read_text()
        anchor = "if (nxmore_) {"
        assert code.count(anchor) == sites
        assert code.count("3 * nxmore_") == sites * int(batch)
        code, n = re.subn(r"(s\[\d+\]) = bender_native_slice_result\(nxhit_->key, nxmore_\);",
                          r"\g<0> if (\1.u64 == nxhit_->key.u64) abort();", code)
        assert n == sites
        native.write_text(code.replace(anchor, anchor + f"""
#ifdef BENDER_WPO_SLICE_HIT_PROBE
            int cap = {batch} && sizeof(BenderStringHead) + nxwidth_ + 1u <= 64u ? 63 : 7;
            if (nxmore_ > cap) abort();
            if (nxmore_ == 7) fprintf(stderr, "slice-full\\n");
            if (nxmore_ == 63) fprintf(stderr, "slice-long\\n");
#endif
"""))
        run(*cc, *cflags, "-UBENDER_WPO_TABLE_HIT_PROBE", "-DBENDER_WPO_SLICE_HIT_PROBE",
            "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_AOT_TRAINED=1",
            image.with_suffix(".c"), native, archive, *libs, "-o", image)
        for case in ("slots", "hits", "miss", "buffer", "wide", "fraction", "weak", "range",
                     "empty", "prototype", "error", "repeat", "mixed", "batches", "prefix"):
            oracle = run(cli, "--no-jit", fixture, case, **VERIFY_GC)
            if oracle.stdout != f"{case} ok\n".encode() or oracle.stderr:
                raise RuntimeError(f"slice VM/{case}: unexpected output")
            for mode in ({}, {"BENDER_NATIVE_FORCE_DEOPT": "1"},
                         {"BENDER_TIMESLICE": "1", "BENDER_QUANTUM_REFILL": "0"},
                         {"BENDER_NATIVE_NO_CONTINUATION": "1"}):
                result = run(image, case, **mode, **VERIFY_GC)
                full = result.stderr.count(b"slice-full\n")
                long = result.stderr.count(b"slice-long\n")
                result.stderr = result.stderr.replace(b"slice-full\n", b"").replace(b"slice-long\n", b"")
                count = linked_counts(result, oracle, sites, f"slice/{case}/{mode}", slice_probe)
                if ("BENDER_NATIVE_FORCE_DEOPT" in mode or "BENDER_NATIVE_NO_CONTINUATION" in mode
                        or case not in ("hits", "slots", "error", "repeat", "mixed", "batches", "prefix")):
                    assert count == 0, (case, mode, count)
                    assert full == long == 0, (case, mode, full, long)
                elif not mode and case in ("slots", "repeat", "mixed"):
                    assert count == {"slots": 11, "repeat": 4, "mixed": 14}[case], (case, count)
                    assert full == (batch == "0" and case != "repeat"), (case, full)
                elif not mode and case == "batches":
                    assert count == 4 * sum((7, 8, 9, 63, 64, 65, 128, 129)), count
                    assert long == 12 * int(batch) and full > 0, (long, full)
                elif not mode and case == "prefix":
                    assert count == 125 and long == int(batch), (count, long)
                elif case == "hits" and not mode:
                    assert 48000 < count <= 95998, (case, mode, count)
                elif case == "error":
                    assert count <= 2, (case, mode, count)
    print("slice: native entry, hit/miss, type, bounds, prototype, GC, quantum and deopt passed")

    _, generated = generate(
        "direct-fixture", DIRECT, BENDER_WPO_TABLE_HIT="1", BENDER_WPO_TABLE_REUSE="1",
        BENDER_NATIVE_S1A="0", BENDER_NATIVE_S4="0", BENDER_NATIVE_CONT_STATIC="0",
        BENDER_NATIVE_MAIN_REGION="0", BENDER_NATIVE_PRIVATE_CALLS="0",
        BENDER_NATIVE_SCALAR_STRIPS="0", BENDER_NATIVE_LOOP_STRIP="0", BENDER_NATIVE_LOOP_STRIPS="0",
        BENDER_CODEGEN_SUPEROPS="1",
    )
    direct = work / "direct"
    run(*cc, *cflags, "-UNDEBUG", "-I", generated, "-I", source / "core",
        *direct_defines(generated), ROOT / "test/c/wpo-table-direct.c", archive, *libs, "-o", direct)
    result = run(direct, f"(do\n{DIRECT.read_text()}\n)", BENDER_CODEGEN_SUPEROPS="1", **VERIFY_GC)
    print(result.stdout.decode(), end="")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="wpo-table-direct-", dir=ROOT.parent) as folder:
        qualify(Path(folder))

"""AI-authored linked Stage 1 AOT recovery regression.

Requires Clang and a native-executors build on a supported binary64 NaN-boxing
host. Run with `python3 -B test/wpo-aot-live.py`; WPO_MACHINE_BUILD and
BENDER_TOOLS may override the build and tools directories for qualification.
On AArch64 macOS/Linux, add `--arm64` to require physical recovery.
Use `--i32` for signed C storage recovery and late overflow replay.
"""
import argparse
import json
import os
from pathlib import Path
import platform
import re
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()
TOOLS = Path(os.environ.get("BENDER_TOOLS", ROOT / "tools")).resolve()
SOURCE = ROOT / "test/fixtures/wpo-aot-machine.ben"


def check(work, arm64, predicates=False, i32=False, math_passes=False):
    env = {key: value for key, value in os.environ.items() if not key.startswith("BENDER_")}
    env.update(BENDER_TOOLS=str(TOOLS), BENDER_WPO_AOT_MACHINE="1", BENDER_WPO_AOT_RECOVERY="1",
               BENDER_WPO_MACHINE_PREDICATES=str(int(predicates)),
               BENDER_WPO_GLOBAL_PREDICATES=str(int(predicates)),
               BENDER_WPO_MACHINE_I32=str(int(i32)), BENDER_WPO_GLOBAL_I32=str(int(i32)),
               BENDER_WPO_AOT_MACHINE_ARM64="1" if arm64 else "0",
               BENDER_WPO_PGO="1", BENDER_WPO_SCALAR="1", BENDER_WPO_SITES="1",
               BENDER_JIT="off", BENDER_NO_PROFILE="1", BENDER_TIMESLICE="0",
               XDG_CACHE_HOME=str(work / "cache"))
    if math_passes:
        env.update(BENDER_WPO_MACHINE_RANGES="1", BENDER_WPO_MACHINE_EDGE_FACTS="1",
                   BENDER_WPO_MACHINE_RECOVERY_COPIES="1", BENDER_WPO_MACHINE_NAN_CHAIN="1",
                    BENDER_WPO_MACHINE_ARM64_FAST="1", BENDER_WPO_MACHINE_DOUBLE="1")
    flags = [os.environ.get("CC", "clang"), "-std=c99", "-O3", "-fno-trapping-math",
             "-ffp-contract=off", "-UNDEBUG", "-I", BUILD, "-I", ROOT / "src/include",
             "-I", ROOT / "src/conf"]
    libs = [BUILD / "libbender.a", *shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -lpthread -ldl"))]

    def run(*argv):
        result = subprocess.run(argv, cwd=work, env=env, stdin=subprocess.DEVNULL,
                                capture_output=True, timeout=180)
        if result.returncode:
            raise RuntimeError((argv, result.stdout.decode(), result.stderr.decode()))
        return result

    def generate(source, exe, required):
        # The CLI infers its link directory from BENDER_TOOLS. Emit only so
        # the runtime and emitter can come from different worktrees.
        result = run(BUILD / "bender", "--aot", source, "--native", "--native-telemetry",
                     "--no-jit", "--no-auto-pgo", "-c", "-o", exe)
        generated = exe.with_name(exe.name + "-native")
        manifest = dict(line.split(" ", 1)[::-1] for line in
                        (generated / "native-executors.txt").read_text().splitlines())
        native = (generated / "native.c").read_text()
        assert ("/* machine-predicates:" in native) == predicates
        assert ("/* machine-i32:" in native) == i32
        if i32:
            # Require actual raw recovery of a loop carry. The mixed division
            # fixture retains its floating-point dependency chain.
            # AI-authored by OpenAI GPT-6.3 Astra.
            for name in set(required) - {"divide-down"}:
                body = native.split(f"static int machine_fn_{manifest[name]}(", 1)[1].split("\n}", 1)[0]
                fields = re.findall(r"run->frame\[\d+\] = bender_wrap_number\(\(double\)(v\d+)\);", body)
                assert fields and all(f"int32_t {v};" in body for v in fields), name
                assert "wide < INT32_MIN" in body and "int32_t phi_" in body, name
        if predicates:
            # The boxed executor is the independent frame oracle. Also check
            # that the interrupted slot comes from the selected raw vreg.
            for name in required:
                body = native.split(f"static int machine_fn_{manifest[name]}(", 1)[1].split("\n}", 1)[0]
                fields = re.findall(r"run->frame\[\d+\] = bender_wrap_boolean\((v\d+)\);", body)
                assert fields and all(f"int {v};" in body and f"if ({v})" in body for v in fields), name
        if arm64:
            log = (result.stdout + result.stderr).decode()
            physical = {(ident, name): int(frame) for ident, name, frame in
                        re.findall(r"^wpo-machine-arm64 (\d+) (\S+) frame=(\d+)$", log, re.M)}
            for name in required:
                ident = manifest[name]
                label = f"Lnx_arm64_{ident}_raw:\\n"
                assert (ident, name) in physical, f"{name} did not emit a physical body:\n{log}"
                assert label in native, (name, ident)
                if name == "spill-recovery":
                    assert physical[ident, name] > 0
                    assembly = native.split(label, 1)[1].split("\n);", 1)[0]
                    spill_to_frame = r'ldr x16, \[sp, #\d+\]\\n"\s+"\\tstr x16, \[x17, #\d+\]'
                    assert re.search(spill_to_frame, assembly), name
        return generated, manifest

    def probe(generated, defines, late_suspend=False):
        binary = work / ("probe-late-suspend" if late_suspend else "probe")
        run(*flags, "-iquote", ROOT / "src/core", "-I", generated,
            f"-DTEST_ARM64={int(arm64)}", f"-DTEST_LATE_SUSPEND={int(late_suspend)}",
            f"-DTEST_I32={int(i32)}", *defines,
            ROOT / "test/wpo-aot-live.c", *libs, "-o", binary)
        print(run(binary).stdout.decode().strip())

    probes = [("exchange", "EXCHANGE"), ("divide-down", "DIVIDE")]
    if i32:
        probes.append(("accumulate", "ACCUMULATE"))
    source = SOURCE
    if math_passes:
        # Append only for the math gate; preserve other fixtures' definition IDs.
        # AI-authored by OpenAI GPT-6.3 Astra.
        source = work / "with-double.ben"
        source.write_text(SOURCE.read_text() + """
(defn double-down [n x]
  (var i 0)
  (var value x)
  (while (< i n)
    (set value (* 2 value))
    (set i (+ i 1)))
  value)
(print (double-down n 3))
""")
        probes.append(("double-down", "DOUBLE"))
    generated, manifest = generate(source, work / "app", tuple(name for name, _ in probes))
    if math_passes and arm64:
        asm = (generated / "native.c").read_text().split(
            f"Lnx_arm64_{manifest['double-down']}_raw:\\n", 1)[1].split("\n);", 1)[0]
        assert "fmul " not in asm and re.search(r"fadd d\d+, (d\d+), \1\\n", asm), asm
    defines = []
    for name, prefix in probes:
        ident = int(manifest[name])
        defines.extend((f"-D{prefix}_CODE=nx_{ident}_code", f"-D{prefix}_BODY=nx_machine_{ident}"))
    probe(generated, defines)
    if arm64:
        # Inject only in a copy of the probe: at poll three of the case
        # starting at 13, the shadow must have paid two polls already.
        # x1 points to the live suspension flag, x3 to the shadow.
        instrumented = work / "late-suspend-native"
        instrumented.mkdir()
        native = (generated / "native.c").read_text()
        attempt = '    "\\tadd w4, w4, #1\\n"\n'
        poll = '    "\\tldr w16, [x1]\\n"\n'
        inject = ('    "\\tcmp w4, #3\\n"\n'
                  '    "\\tb.ne 9f\\n"\n'
                  '    "\\tldr w16, [x3]\\n"\n'
                  '    "\\tcmp w16, #11\\n"\n'
                  '    "\\tb.ne 9f\\n"\n'
                  '    "\\tmov w16, #1\\n"\n'
                  '    "\\tstr w16, [x1]\\n"\n'
                  '    "9:\\n"\n')
        assert native.count(attempt + poll) >= 2
        (instrumented / "native.c").write_text(native.replace(attempt + poll, attempt + inject + poll))
        probe(instrumented, defines, late_suspend=True)

    # A real scheduler turn also tests the VM's reserved next-frame header,
    # attachment, interrupt delivery, parked GC roots and resumed jump.
    # Spilled leaves must use the active mapping for either stack policy.
    env.update(BENDER_TIMESLICE="1", BENDER_GC_VERIFY="1", BENDER_HEAP_VERIFY="1",
               BENDER_NUM_THREADS="1")
    fixture = ROOT / "test/fixtures/wpo-aot-live.ben"
    exe = work / "fibers"
    report = work / "work.json"
    expected = run(BUILD / "bender", "--no-jit", fixture).stdout
    names = {"rotate", "spill-recovery"}
    generated, _ = generate(fixture, exe, names)
    run(*flags, "-DBENDER_AOT_NATIVE_INIT", exe.with_suffix(".c"), generated / "native.c", *libs, "-o", exe)
    for shared, force in (("0", "0"), ("1", "0"), ("1", "1")):
        env["BENDER_SHARED_STACKS"] = shared
        env["BENDER_NATIVE_FORCE_DEOPT"] = force
        actual = run(exe, "--work-profile", report).stdout
        assert actual == expected, (force, actual, expected)
        data = json.loads((work / "work.json.sites.json").read_text())
        assert not data["dropped"] and not data["truncated"]
        stops = [r for r in data["sites"] if r["machine_recoveries"]]
        if force == "0":
            assert len(stops) == len(names) and {row["name"] for row in stops} == names, stops
            for row in stops:
                assert row["op"] == "JOP_JUMP", row
                assert 0 < row["machine_recoveries"] <= row["interrupts"], row
                print(f"AOT scheduled recovery (shared={shared}): {row['name']} {row['machine_recoveries']} at PC {row['pc']}")
        else:
            assert not stops and not any(r["machine_hits"] for r in data["sites"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--math-passes", action="store_true", help="exercise optimized poll recovery")
    backend = parser.add_mutually_exclusive_group()
    backend.add_argument("--arm64", action="store_true", help="require the physical AArch64 backend")
    backend.add_argument("--predicates", action="store_true", help="require raw Boolean C storage and exact recovery")
    backend.add_argument("--i32", action="store_true", help="require checked signed C storage and exact recovery")
    args = parser.parse_args()
    if args.arm64 and (platform.machine() not in ("arm64", "aarch64")
                       or platform.system() not in ("Darwin", "Linux")):
        parser.error("--arm64 requires an AArch64 macOS/Linux host")
    with tempfile.TemporaryDirectory(prefix="aot-live-", dir=ROOT.parent) as folder:
        check(Path(folder), args.arm64, args.predicates, args.i32, args.math_passes)

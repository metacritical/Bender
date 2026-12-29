"""AI-authored ordinary-array differential for an executor-enabled macOS arm64 build."""
import os
from pathlib import Path
import platform
import re
import shlex
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "bench"))
from wpo_spec_layout import AOT_FLAGS, FORCED, WPO


CLI = ROOT / "build/bender"
SOURCE = ROOT / "test/fixtures/wpo-array-induction.ben"
SWITCH = "BENDER_WPO_ARRAY_INDUCTION"
MARKER = b"/* array induction index */"


def update_range_probe(code, ident):
    # Bind the live fixture to the probe incremented by update-range!'s
    # decode guard and shared with the generic twin it branches to.
    guard = re.compile(
        rb"^if \(!nxls_decode_\([^\n]+\)\) \{\n"
        rb"#ifdef BENDER_NATIVE_LOOP_STRIP_PROBE\n"
        rb"(nxls_nx_" + ident.encode() + rb"_\d+)_spec_probe_\[1\]\+\+;\n"
        rb"#endif\nreturn \1_g\(", re.M)
    strips = set(guard.findall(code))
    assert len(strips) == 1, ("expected one guarded update-range! strip", strips)
    return strips.pop().decode() + "_spec_probe_"


def qualify(work, commit_probe=False, decode=False):
    (work / "cache").mkdir()
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_TOOLS=str(ROOT / "tools"),
               BENDER_PATH=str(ROOT / "lib"), XDG_CACHE_HOME=str(work / "cache"), TMPDIR=str(work))
    if decode:
        env["BENDER_WPO_RANGE_DECODE"] = "1"
    libs = shlex.split(os.environ.get("WPO_MACHINE_CLIBS", "-lm -lpthread -ldl"))

    def run(*cmd, **settings):
        result = subprocess.run(cmd, capture_output=True, cwd=work, env={**env, **settings}, timeout=120)
        if result.returncode:
            raise RuntimeError(f"{cmd}: {result.returncode}\n{result.stderr.decode(errors='replace')[-3000:]}")
        return result

    def build(label, **settings):
        exe = work / label
        run(CLI, "--aot", SOURCE, *AOT_FLAGS, "--native-telemetry",
            "--ldflags", "-DBENDER_NATIVE_LOOP_STRIP_PROBE", "-o", exe,
            **{**WPO, "BENDER_WPO_SPEC": "1", **settings})
        folder = work / (label + "-native")
        code = (folder / "native.c").read_bytes()
        manifest = (folder / "native-executors.txt").read_bytes()
        return exe, code, manifest

    expected = {args: run(CLI, "--no-jit", SOURCE, *args).stdout for args in ((), ("scheduled",))}
    assert expected[()] == b"array induction ok\n"
    assert expected[("scheduled",)] == b"scheduled ok\n" + expected[()]
    off = build("off", **{SWITCH: "0"})
    assert off[1:] == build("unset")[1:], "flag-off code or executor identity changed"
    on = build("on", **{SWITCH: "1"})
    assert off[2] == on[2] and MARKER not in off[1] and MARKER in on[1]
    for enabled, (exe, code, manifest) in enumerate((off, on)):
        if decode:
            assert b"!nxls_inrange_(" not in code
        for args, oracle in expected.items():
            for settings in ({}, FORCED, {"BENDER_HEAP_VERIFY": "1", "BENDER_GC_VERIFY": "1"},
                             {"BENDER_QUANTUM_REFILL": "0"}, {"BENDER_QUANTUM_REFILL": "1"}):
                result = run(exe, *args, **settings)
                assert result.stdout == oracle, (exe, args, settings, result.stdout)
                events = sum(map(int, re.findall(rb"^array-strip: inducted=(\d+)$", result.stderr, re.M)))
                if not settings:
                    assert bool(events) == bool(enabled), (exe, args, result.stderr[-1000:])
                    print(exe.name, args, "sites", code.count(MARKER), "accesses", events)
                elif not enabled:
                    assert events == 0
        ids = dict(row.split(" ", 1)[::-1] for row in manifest.decode().splitlines())
        ident = ids["update-range!"]
        native = work / (exe.name + "-native")
        source = SOURCE.read_text()
        definition = source[source.index("(defn update-range!"):source.index("(defn shift-down!")]
        defines = [f"-DUPDATE_CODE=nx_{ident}_code"]
        if commit_probe:
            defines.append("-DBENDER_NATIVE_COMMIT_PROBE=1")
        if enabled:
            defines.append(f"-DUPDATE_HITS=nxls_nx_{ident}_array_inducted_")
        if decode:
            defines.append(f"-DUPDATE_RANGE_PROBE={update_range_probe(code, ident)}")
        for barrier in (0, 1):
            probe = work / f"live-{enabled}-{barrier}"
            run(os.environ.get("CC", "cc"), "-std=c99", "-O3", "-fno-fast-math", "-ffp-contract=off",
                "-UNDEBUG", "-DBENDER_NATIVE_EXECUTORS", "-DBENDER_NATIVE_LOOP_STRIP_PROBE",
                f"-DBENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE={barrier}", *defines,
                "-I", ROOT / "build", "-I", ROOT / "src/include", "-I", ROOT / "src/conf",
                "-iquote", ROOT / "src/core", "-I", native, SOURCE.with_name("wpo-array-induction-live.c"),
                 ROOT / "build/libbender.a", *libs, "-o", probe)
            print(run(probe, definition, BENDER_QUANTUM_REFILL="0").stdout.decode().strip())
    # No WPO must suppress the experiment even when the caller opts in.
    run(CLI, "build", SOURCE, "--production", "--no-wpo", "--no-pgo", "--no-jit",
        "-o", work / "plain", **{SWITCH: "1"})
    plain = (work / "plain-native/native.c").read_bytes()
    assert MARKER not in plain and b"NXLS_RANGE_DECODE" not in plain
    assert run(work / "plain").stdout == expected[()]
    if decode:
        print("PASS update-range! decode guard acceptance, refusal and generic twin")
    print("PASS ordinary-array induction, mutation order, aliases, scheduler, GC and forced fallback")


if __name__ == "__main__":
    if set(sys.argv[1:]) - {"--commit-probe", "--decode"} or not __debug__:
        raise SystemExit("run with assertions enabled and optional --commit-probe and --decode")
    if (platform.system(), platform.machine()) != ("Darwin", "arm64"):
        raise SystemExit("requires macOS arm64")
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as scratch:
        qualify(Path(scratch), "--commit-probe" in sys.argv, "--decode" in sys.argv)

"""AI-authored linked guard and recovery qualification on macOS arm64."""
import argparse
import os
from pathlib import Path
import platform
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "bench"))
from wpo_spec_layout import AOT_FLAGS, FORCED, WPO

SWITCH = "BENDER_WPO_INDUCTION"
FIXTURE = ROOT / "test/fixtures/wpo-induction.ben"
FUNCTIONS = {
    "reverse32!": ("REVERSE", 4),
    "shift32!": ("SHIFT", 2),
    "fill32!": ("FILL", 1),
    "fill32-overflow!": ("OVERFLOW", 1),
}


def qualify(work, baseline):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_PATH=str(ROOT / "lib"), BENDER_NO_PROFILE="1", BENDER_JIT="off",
               XDG_CACHE_HOME=str(work / "cache"), BENDER_NUM_THREADS="1",
               BENDER_NATIVE_RECURSIVE="0")

    def run(*cmd, **settings):
        result = subprocess.run(cmd, env=dict(env, **settings), capture_output=True,
                                timeout=180, cwd=ROOT)
        if result.returncode:
            raise RuntimeError(f"{cmd}: {result.returncode}\n"
                               f"{result.stderr.decode(errors='replace')[-6000:]}")
        return result

    cli = ROOT / "build/bender"

    def build(name, value=None, source_cli=cli, tools=ROOT / "tools"):
        exe = work / name
        settings = dict(WPO, BENDER_WPO_SPEC="1", BENDER_WPO_TVEC_BOUNDS="0",
                        BENDER_WPO_S32_FLOW="1", BENDER_TOOLS=str(tools))
        if value is not None:
            settings[SWITCH] = value
        run(source_cli, "--aot", FIXTURE, *AOT_FLAGS, "--native-telemetry",
            "--ldflags", "-DBENDER_NATIVE_LOOP_STRIP_PROBE", "-o", exe, **settings)
        native = work / (name + "-native")
        return exe, native, (native / "native.c").read_bytes(), (native / "native-executors.txt").read_bytes()

    expected = run(cli, "--no-jit", FIXTURE).stdout
    assert expected.endswith(b"induction ok\n")
    off = build("off", "0")
    assert off[2:] == build("unset")[2:], "explicitly disabled and unset emission differ"
    if baseline:
        reference = build("reference", source_cli=baseline / "build/bender",
                          tools=baseline / "tools")
        assert off[2:] == reference[2:], "disabled emission differs from baseline"
    assert b"nxls_induction_index_" not in off[2]
    on = build("on", "1")
    source = FIXTURE.read_text()
    definitions = "\n".join(source[source.index(f"(defn {name}"):source.index(f"(s/fdef {name}")]
                            for name in FUNCTIONS)
    for enabled, (exe, native, raw_code, manifest) in enumerate((off, on)):
        ids = dict(row.split(" ", 1)[::-1] for row in manifest.decode().splitlines())
        code = raw_code.decode()
        regular = run(exe)
        assert regular.stdout == expected
        events = re.findall(rb"^typed-strip: reused=\d+ inducted=(\d+)$", regular.stderr, re.M)
        assert bool(sum(map(int, events))) == bool(enabled), regular.stderr.decode()
        defines = []
        for name, (var, count) in FUNCTIONS.items():
            ident = ids[name]
            strip, = re.findall(rf"\bint32_t (nxls_nx_{ident}_\d+)\(", code)
            variants = [strip]
            if f"static int {strip}_spec_ = 1;" in code:
                defines.append(f"-D{var}_SPEC={strip}_spec_")
                variants.append(strip + "_g")
            if enabled:
                for variant in variants:
                    body = code.split(f"int32_t {variant}(", 1)[1].split("#undef NXLS_RETURN", 1)[0]
                    bounds, = [line for line in body.splitlines() if "/* s32 induction bounds */" in line]
                    upper_key = "nxls_ind_right_ - 1" if var in ("FILL", "OVERFLOW") else "nxls_ind_right_"
                    assert f"{upper_key} >= nxls_n" in bounds, bounds
                    assert body.count("/* s32 induction index */") == count, body
                    assert "double nxls_ky_" not in body, body
                    assert "++nxls_ind_left_;" in body, body
                    assert ("--nxls_ind_right_;" in body) == (var == "REVERSE"), body
            if var != "OVERFLOW":
                assert re.search(rf"loop-strip-probe {strip} refused=\d+ exits=[1-9]\d*",
                                 regular.stderr.decode()), regular.stderr.decode()
            defines.extend((f"-D{var}_CODE=nx_{ident}_code", f"-D{var}_STRIP={strip}_probe_"))
        for refill in ("0", "1"):
            scheduled = run(exe, "refill", BENDER_QUANTUM_REFILL=refill, BENDER_SCHED_FAIRTICK="0")
            assert scheduled.stdout == b"refill fill ok\n" + expected, scheduled.stdout
            count, = re.findall(rb"^induction fill refills=(\d+)$", scheduled.stderr, re.M)
            assert bool(int(count)) == (refill == "1"), scheduled.stderr
            if enabled:
                total, = re.findall(rb"^typed-strip: reused=\d+ inducted=(\d+)$", scheduled.stderr, re.M)
                assert int(total) - sum(map(int, events)) == 4096, scheduled.stderr
            print("induction", enabled, "refill", refill, "grants", int(count))
        for settings in (FORCED, {"BENDER_QUANTUM_REFILL": "0"},
                         {"BENDER_HEAP_VERIFY": "1", "BENDER_GC_VERIFY": "1"}):
            assert run(exe, **settings).stdout == expected
        probe = work / f"probe-{enabled}"
        run(os.environ.get("CC", "cc"), "-std=c99", "-O3", "-fno-fast-math", "-ffp-contract=off",
            "-UNDEBUG", "-DBENDER_NATIVE_EXECUTORS", "-DBENDER_NATIVE_LOOP_STRIP_PROBE",
            "-Ibuild", "-Isrc/include", "-Isrc/conf", "-iquote", "src/core", "-I", native,
            f"-DFAST={enabled}", *defines, "test/wpo-induction-live.c", "build/libbender.a",
            "-lm", "-lpthread", "-ldl", "-o", probe)
        print(run(probe, definitions, BENDER_QUANTUM_REFILL="0").stdout.decode().strip())
    print("PASS linked S32 induction bounds, guard refusal, and forced VM parity")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--baseline", type=Path, help="built reference checkout for flag-off byte parity")
    args = parser.parse_args()
    if platform.system() != "Darwin" or platform.machine() != "arm64":
        raise SystemExit("requires macOS arm64 and a native executor build")
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as directory:
        qualify(Path(directory), args.baseline.resolve() if args.baseline else None)

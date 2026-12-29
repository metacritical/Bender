"""AI-authored linked S32 native-nest qualification on macOS arm64."""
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

FIXTURE = ROOT / "test/fixtures/wpo-nested-induction.ben"
PROBE = ROOT / "test/fixtures/wpo-nested-induction-live.c"
SWITCH = "BENDER_WPO_NESTED_INDUCTION"
SHADOW = "BENDER_WPO_NESTED_SHADOW"
SHIFT = "nested-shift32!"
MIXED = "nested-mixed-step32!"
PREFIX = "nested-prefix32!"


def strip_bodies(code, ident):
    pattern = rf"\bint32_t (nxls_nx_{ident}_\d+(?:_[gc])?)\("
    return {match[1]: code[match.end():].split("#undef NXLS_RETURN", 1)[0]
            for match in re.finditer(pattern, code)}


def outer_strip(bodies):
    name, = (name for name, body in bodies.items()
             if not name.endswith(("_g", "_c")) and "nxls_bx_" in body)
    return name


def qualify(work, baseline):
    env = {key: value for key, value in os.environ.items()
           if not key.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_PATH=str(ROOT / "lib"), BENDER_NO_PROFILE="1", BENDER_JIT="off",
               XDG_CACHE_HOME=str(work / "cache"), BENDER_NUM_THREADS="1",
               BENDER_NATIVE_RECURSIVE="0")

    def run(*command, **settings):
        result = subprocess.run(command, env=dict(env, **settings), cwd=ROOT,
                                capture_output=True, timeout=180)
        if result.returncode:
            raise RuntimeError(f"{command}: {result.returncode}\n"
                               f"{result.stderr.decode(errors='replace')[-6000:]}")
        return result

    def build(name, checkout=ROOT, **switches):
        exe = work / name
        settings = dict(WPO, BENDER_WPO_SPEC="1", BENDER_WPO_TVEC_BOUNDS="0",
                        BENDER_WPO_S32_FLOW="1", BENDER_WPO_INDUCTION="1",
                        BENDER_TOOLS=str(checkout / "tools"), **switches)
        run(checkout / "build/bender", "--aot", FIXTURE, *AOT_FLAGS, "--native-telemetry",
            "--ldflags", "-DBENDER_NATIVE_LOOP_STRIP_PROBE", "-o", exe, **settings)
        native = work / (name + "-native")
        return exe, native, (native / "native.c").read_bytes(), (native / "native-executors.txt").read_bytes()

    expected = run(ROOT / "build/bender", "--no-jit", FIXTURE).stdout
    assert expected.endswith(b"nested induction ok\n")
    off = build("off", **{SWITCH: "0"})
    assert off[2:] == build("unset")[2:], "disabled and unset emission differ"
    if baseline:
        assert off[2:] == build("baseline", baseline)[2:], "disabled emission differs from baseline"
    on = build("on", **{SWITCH: "1"})
    assert off[2:] == build("shadow-only", **{SHADOW: "1"})[2:]
    assert on[2:] == build("shadow-off", **{SWITCH: "1", SHADOW: "0"})[2:]
    shadow = build("shadow", **{SWITCH: "1", SHADOW: "1"})
    assert shadow[3] == on[3] == off[3], "enabling nested induction changed executor identities"

    source = FIXTURE.read_text()
    definition = source[source.index(f"(defn {SHIFT}"):source.index(f"(s/fdef {SHIFT}")]
    prefix_definition = source[source.index(f"(defn {PREFIX}"):source.index(f"(s/fdef {PREFIX}")]
    for mode, (exe, native, raw_code, manifest) in enumerate((off, on, shadow)):
        enabled = int(mode > 0)
        code = raw_code.decode()
        ids = dict(row.split(" ", 1)[::-1] for row in manifest.decode().splitlines())
        prefix = strip_bodies(code, ids[PREFIX])
        assert any("/* nested s32 exact shadows */" in body for body in prefix.values()) == (mode == 2)
        bodies = strip_bodies(code, ids[SHIFT])
        shift = outer_strip(bodies)
        mixed_bodies = strip_bodies(code, ids[MIXED])
        mixed = outer_strip(mixed_bodies)
        for body in mixed_bodies.values():
            assert "nested s32 induction" not in body
        variants = [shift] + [shift + suffix for suffix in ("_g", "_c") if shift + suffix in bodies]
        for name in variants:
            body = bodies[name]
            if enabled:
                entry, = (line for line in body.splitlines() if "nested s32 induction entry" in line)
                bounds, = (line for line in body.splitlines() if "nested s32 induction bounds" in line)
                header = int(re.search(r"nxls_nind(\d+)_left_", entry)[1])
                exit_pc = header + 2
                cold = f"nxls_xb_{shift.rsplit('_', 1)[1]}_{exit_pc}_"
                assert f"goto {cold};" in entry and f"goto {cold};" in bounds
                assert f"nxls_nind{header}_right_ >= nxls_n" in bounds, bounds
                assert f"++nxls_nind{header}_left_;" in body
                assert body.split(f"{cold}:;", 1)[1].split("NXLS_RETURN(", 1)[1].startswith(f"{exit_pc});")
                assert body.count("/* nested s32 induction index */") == 2
                assert "double nxls_ky_" not in body
            else:
                assert "nested s32 induction" not in body

        regular = run(exe)
        assert regular.stdout == expected
        events = re.findall(rb"^typed-nested-strip: inducted=(\d+)$", regular.stderr, re.M)
        assert bool(sum(map(int, events))) == bool(enabled), regular.stderr.decode()
        reused = re.findall(rb"^typed-nested-strip: shadows=(\d+)$", regular.stderr, re.M)
        if mode == 2:
            assert sum(map(int, reused)) >= 3, regular.stderr
            assert sum(map(int, events)) == checked, regular.stderr
        else:
            assert not reused
            checked = sum(map(int, events))
        for refill in ("0", "1"):
            scheduled = run(exe, "refill", BENDER_QUANTUM_REFILL=refill, BENDER_SCHED_FAIRTICK="0")
            assert scheduled.stdout == b"refill ok\n" + expected, scheduled.stdout
            if enabled:
                grants, = re.findall(rb"^typed-nested-strip: refills=(\d+)$", scheduled.stderr, re.M)
                assert bool(int(grants)) == (refill == "1"), scheduled.stderr
                if refill == "1":
                    total, = re.findall(rb"^typed-nested-strip: inducted=(\d+)$", scheduled.stderr, re.M)
                    assert int(total) - sum(map(int, events)) == 8192, scheduled.stderr
                print("nested refill", refill, "grants", int(grants))
        for name in (shift, mixed):
            assert re.search(rf"loop-strip-probe {name} refused=\d+ exits=[1-9]\d*",
                             regular.stderr.decode()), regular.stderr.decode()
        for settings in (FORCED, {"BENDER_QUANTUM_REFILL": "0"},
                         {"BENDER_HEAP_VERIFY": "1", "BENDER_GC_VERIFY": "1"}):
            assert run(exe, **settings).stdout == expected

        probe = work / f"probe-{mode}"
        defines = [f"-DSHIFT_CODE=nx_{ids[SHIFT]}_code", f"-DSHIFT_STRIP={shift}_probe_"]
        defines.extend([f"-DPREFIX_CODE=nx_{ids[PREFIX]}_code", f"-DSHADOW={int(mode == 2)}"])
        if f"static int {outer_strip(prefix)}_spec_ = 1;" in code:
            defines.append(f"-DPREFIX_SPEC={outer_strip(prefix)}_spec_")
        if f"static int {shift}_spec_ = 1;" in code:
            defines.append(f"-DSHIFT_SPEC={shift}_spec_")
        run(os.environ.get("CC", "cc"), "-std=c99", "-O3", "-fno-fast-math", "-ffp-contract=off",
            "-UNDEBUG", "-DBENDER_NATIVE_EXECUTORS", "-DBENDER_NATIVE_LOOP_STRIP_PROBE",
            "-Ibuild", "-Isrc/include", "-Isrc/conf", "-iquote", "src/core", "-I", native,
            f"-DNESTED={enabled}", *defines, PROBE, "build/libbender.a",
            "-lm", "-lpthread", "-ldl", "-o", probe)
        print(run(probe, definition, prefix_definition, BENDER_QUANTUM_REFILL="0").stdout.decode().strip())
    print("PASS linked nested S32 induction, unproven latch rejection and forced VM parity")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--baseline", type=Path, help="built reference checkout for flag-off byte parity")
    args = parser.parse_args()
    if platform.system() != "Darwin" or platform.machine() != "arm64":
        raise SystemExit("requires macOS arm64 and a native executor build")
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as directory:
        qualify(Path(directory), args.baseline.resolve() if args.baseline else None)

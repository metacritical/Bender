"""AI-authored linked f64 load-reuse qualification on macOS arm64."""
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

SWITCH = "BENDER_WPO_VECTOR_REUSE"
FIXTURE = ROOT / "test/fixtures/wpo-vector-reuse.ben"


def strip_body(code, ids, function):
    strip, = re.findall(rf"\bint32_t (nxls_nx_{ids[function]}_\d+)\(", code)
    body = code.split(f"int32_t {strip}(", 1)[1].split("#undef NXLS_RETURN", 1)[0]
    return strip, body


def qualify(work, baseline):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_PATH=str(ROOT / "lib"), BENDER_NO_PROFILE="1", BENDER_JIT="off",
               XDG_CACHE_HOME=str(work / "cache"), BENDER_NUM_THREADS="1",
               BENDER_NATIVE_RECURSIVE="0")
    cli = ROOT / "build/bender"

    def run(*cmd, **settings):
        result = subprocess.run(cmd, env=dict(env, **settings), capture_output=True,
                                timeout=180, cwd=ROOT)
        if result.returncode:
            raise RuntimeError(f"{cmd}: {result.returncode}\n"
                               f"{result.stderr.decode(errors='replace')[-6000:]}")
        return result

    def build(name, value=None, source_cli=cli, tools=ROOT / "tools"):
        exe = work / name
        settings = dict(WPO, BENDER_WPO_SPEC="0", BENDER_WPO_TVEC_BOUNDS="0",
                        BENDER_WPO_F64_FLOW="0", BENDER_WPO_VECTOR_INDEX="0",
                        BENDER_WPO_VECTOR_VARIANTS="0", BENDER_TOOLS=str(tools))
        if value is not None:
            settings[SWITCH] = value
        run(source_cli, "--aot", FIXTURE, *AOT_FLAGS, "--native-telemetry",
            "--ldflags", "-DBENDER_NATIVE_LOOP_STRIP_PROBE", "-o", exe, **settings)
        native = work / (name + "-native")
        return exe, native, (native / "native.c").read_bytes(), (native / "native-executors.txt").read_bytes()

    expected = run(cli, "--no-jit", FIXTURE).stdout
    assert expected == b"vector reuse ok\n"
    off = build("off", "0")
    assert off[2:] == build("unset")[2:], "unset and explicitly disabled emission differ"
    if baseline:
        reference = build("reference", source_cli=baseline / "build/bender", tools=baseline / "tools")
        assert off[2:] == reference[2:], "disabled emission differs from the reference"
    on = build("on", "1")

    source = FIXTURE.read_text()
    definition = source[source.index("(defn reuse64!"):source.index("(defn same64!")]
    for enabled, (exe, native, raw_code, manifest) in enumerate((off, on)):
        ids = dict(row.split(" ", 1)[::-1] for row in manifest.decode().splitlines())
        strip, body = strip_body(raw_code.decode(), ids, "reuse64!")
        _, same = strip_body(raw_code.decode(), ids, "same64!")
        assert "nxls_vreuse_" not in same
        assert body.count("nxls_done_++;") >= 2
        assert body.count("double nxls_ky_") == 5
        if enabled:
            guards = re.findall(r"const int nxls_vreuse_ok\d+_ = ([^;]+);", body)
            assert len(guards) == 1 and guards[0].count(" != ") == 2, body
            assert len(re.findall(r"\? nxls_vreuse_value\d+_ : nxls_ld_f64_", body)) == 2, body
        else:
            assert b"nxls_vreuse_" not in raw_code

        regular = run(exe)
        assert regular.stdout == expected
        assert re.search(rf"loop-strip-probe {strip} refused=\d+ exits=[1-9]\d*",
                         regular.stderr.decode()), regular.stderr.decode()
        for settings in (FORCED, {"BENDER_QUANTUM_REFILL": "0"},
                         {"BENDER_HEAP_VERIFY": "1", "BENDER_GC_VERIFY": "1"}):
            assert run(exe, **settings).stdout == expected
        probe = work / f"probe-{enabled}"
        cc = os.environ.get("CC", "cc")
        run(cc, "-std=c99", "-O3", "-fno-fast-math", "-ffp-contract=off", "-UNDEBUG",
            "-DBENDER_NATIVE_EXECUTORS", "-DBENDER_NATIVE_LOOP_STRIP_PROBE",
            "-Ibuild", "-Isrc/include", "-Isrc/conf", "-iquote", "src/core", "-I", native,
            f"-DCODE=nx_{ids['reuse64!']}_code", f"-DSTRIP={strip}_probe_", f"-DFAST={enabled}",
            "test/wpo-vector-reuse-live.c", "build/libbender.a", "-lm", "-lpthread", "-ldl",
            "-o", probe)
        print(run(probe, definition, BENDER_QUANTUM_REFILL="0").stdout.decode().strip())
    print("PASS linked f64 reuse, ownership and alias fallbacks, and forced VM parity")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--baseline", type=Path, help="built reference checkout for flag-off byte parity")
    args = parser.parse_args()
    if platform.system() != "Darwin" or platform.machine() != "arm64":
        raise SystemExit("requires macOS arm64 and a native executor build")
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as directory:
        qualify(Path(directory), args.baseline.resolve() if args.baseline else None)

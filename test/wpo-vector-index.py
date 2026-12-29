"""AI-authored linked f32/f64 checked-index qualification on macOS arm64."""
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

SWITCH = "BENDER_WPO_VECTOR_INDEX"
FIXTURE = ROOT / "test/fixtures/wpo-vector-index.ben"


def strip_body(code, ids, function):
    ident = ids[function]
    strip, = re.findall(rf"\bint32_t (nxls_nx_{ident}_\d+)\(", code)
    body = code.split(f"int32_t {strip}(", 1)[1].split("#undef NXLS_RETURN", 1)[0]
    return strip, body


def qualify(work, baseline):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_PATH=str(ROOT / "lib"), BENDER_NO_PROFILE="1", BENDER_JIT="off",
               XDG_CACHE_HOME=str(work / "cache"), BENDER_NUM_THREADS="1",
               BENDER_NATIVE_RECURSIVE="0")
    cli = ROOT / "build/bender"

    def run(*cmd, cwd=ROOT, **settings):
        result = subprocess.run(cmd, env=dict(env, **settings), capture_output=True,
                                timeout=180, cwd=cwd)
        if result.returncode:
            raise RuntimeError(f"{cmd}: {result.returncode}\n"
                               f"{result.stderr.decode(errors='replace')[-6000:]}")
        return result

    def build(name, value=None, source_cli=cli, tools=ROOT / "tools", source=FIXTURE, spec="1"):
        exe = work / name
        settings = dict(WPO, BENDER_WPO_SPEC=spec, BENDER_WPO_TVEC_BOUNDS="0",
                        BENDER_TOOLS=str(tools))
        if value is not None:
            settings[SWITCH] = value
        run(source_cli, "--aot", source, *AOT_FLAGS, "--native-telemetry",
            "--ldflags", "-DBENDER_NATIVE_LOOP_STRIP_PROBE", "-o", exe, **settings)
        native = work / (name + "-native")
        code = (native / "native.c").read_bytes()
        manifest = (native / "native-executors.txt").read_bytes()
        return exe, native, code, manifest

    expected = run(cli, "--no-jit", FIXTURE).stdout
    assert expected.endswith(b"vector index ok\n")
    off = build("off", "0")
    unset = build("unset")
    assert off[2:] == unset[2:], "explicitly disabled and unset emission differ"
    if baseline:
        reference = build("reference", source_cli=baseline / "build/bender",
                          tools=baseline / "tools")
        assert off[2:] == reference[2:], "disabled emission differs from baseline"
        # The image compiler shares the VM's symbol counter with the analysis
        # modules. Compare an ordinary typed, macro-using input as well as the
        # explicit Spec fixture, using the same interpreter for both counters.
        # Use dynamic indices: older compilers incorrectly coalesced
        # immediate reads across stores in the alternating-layout fixture.
        ordinary = ROOT / "test/fixtures/wpo-vector-reuse.ben"
        local = build("plain", "0", source=ordinary, spec="0")
        prior = build("prior", source_cli=baseline / "build/bender", tools=baseline / "tools",
                      source=ordinary, spec="0")
        assert local[2:] == prior[2:], "ordinary typed emission differs from baseline"
        assert run(local[0]).stdout == run(prior[0]).stdout == b"vector reuse ok\n"

        def counter(tree, preload):
            code = '(def m (require "./tools/native-typed-arrays")) (print (gensym))'
            if preload:
                code = '(def d (require "./tools/native-loop-strip")) ' + code
            return run(cli, "--no-jit", "-e", code, cwd=tree, BENDER_WPO_SPEC="0",
                       BENDER_TOOLS=str(tree / "tools")).stdout

        for preload in (False, True):
            assert counter(ROOT, preload) == counter(baseline, preload), (
                "typed analysis shifted subsequent generated symbols", preload)
    assert b"tvec index shadow" not in off[2]
    on = build("on", "1")
    source = FIXTURE.read_text()
    definition = source[source.index("(defn touch64!"):source.index("(s/fdef touch64!")]
    for enabled, (exe, native, raw_code, manifest) in enumerate((off, on)):
        ids = dict(row.split(" ", 1)[::-1] for row in manifest.decode().splitlines())
        strip, body = strip_body(raw_code.decode(), ids, "touch64!")
        copy_strip, copy_body = strip_body(raw_code.decode(), ids, "copy32!")
        if enabled:
            assert body.count("double nxls_ky_") == 1, body
            assert body.count("tvec index shadow bounds") == 1, body
            assert body.count("tvec index dominated bounds") == 2, body
            assert copy_body.count("tvec index shadow bounds") >= 2, copy_body
            assert "tvec index dominated bounds" in copy_body, copy_body
            assert "(uint64_t)nxls_vix" in body
            assert re.search(r"\(uint64_t\)nxls_d\d+_l", copy_body), copy_body
        else:
            assert body.count("double nxls_ky_") == 4, body
        regular = run(exe)
        assert regular.stdout == expected
        for marker in (strip, copy_strip):
            assert re.search(rf"loop-strip-probe {marker} refused=\d+ exits=[1-9]\d*",
                             regular.stderr.decode()), regular.stderr.decode()
        for settings in (FORCED, {"BENDER_QUANTUM_REFILL": "0"},
                         {"BENDER_HEAP_VERIFY": "1", "BENDER_GC_VERIFY": "1"}):
            assert run(exe, **settings).stdout == expected
        probe = work / f"probe-{enabled}"
        cc = os.environ.get("CC", "cc")
        run(cc, "-std=c99", "-O3", "-fno-fast-math", "-ffp-contract=off", "-UNDEBUG",
            "-DBENDER_NATIVE_EXECUTORS", "-DBENDER_NATIVE_LOOP_STRIP_PROBE",
            "-Ibuild", "-Isrc/include", "-Isrc/conf", "-iquote", "src/core", "-I", native,
            f"-DCODE=nx_{ids['touch64!']}_code", f"-DSTRIP={strip}_probe_", f"-DFAST={enabled}",
            "test/wpo-vector-index-live.c", "build/libbender.a", "-lm", "-lpthread", "-ldl",
            "-o", probe)
        print(run(probe, definition, BENDER_QUANTUM_REFILL="0").stdout.decode().strip())
    print("PASS f32/f64 checked indices, dominated bounds, linked execution and forced VM parity")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--baseline", type=Path, help="built reference checkout for flag-off byte parity")
    args = parser.parse_args()
    if platform.system() != "Darwin" or platform.machine() != "arm64":
        raise SystemExit("requires macOS arm64 and a native executor build")
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as directory:
        qualify(Path(directory), args.baseline.resolve() if args.baseline else None)

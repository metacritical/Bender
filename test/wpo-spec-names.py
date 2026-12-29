"""AI-authored linked differential test for opt-in named Spec candidates."""
import os
from pathlib import Path
import platform
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "build/bender"
SOURCE = ROOT / "test/fixtures/wpo-spec-names.ben"
CASES = ("valid", "range", "receiver", "invalid", "result-f64", "result-array")
POISON = b"named Spec predicate executed"


def guarded_strips(directory, code, name, guard):
    mapping = (directory / "native-executors.txt").read_text().splitlines()
    ids = [row.split()[0] for row in mapping if row.split()[1:] == [name]]
    assert len(ids) <= 1, (name, ids)
    if not ids:
        return []
    strips = re.findall(rf"int32_t (nxls_nx_{ids[0]}_\d+)\(", code)
    return [strip for strip in strips if re.search(
        guard, code.split(f"int32_t {strip}(", 1)[1].split("#undef NXLS_RETURN", 1)[0]
    )]


def check_emission(exe, build, spec, names):
    notes = [line for line in build.stderr.splitlines() if line.startswith(b"wpo-spec candidate ")]
    for note in (b"bump param=0 :f64-array", b"bump param=1 ", b"make-result ret=:f64-array"):
        assert any(note in line for line in notes) == names, (exe.name, note, build.stderr)
    assert any(b"literal-control param=0 :f64-array" in line for line in notes) == spec, (exe.name, notes)
    assert not any(b"predicate-control" in line for line in notes), (exe.name, notes)

    directory = exe.with_name(exe.name + "-native")
    wrappers = (directory / "native-names.txt").read_text().splitlines()
    assert not set(wrappers).intersection(("predicate-control", "require-one", "ensure-value"))
    generated = (directory / "native.c").read_bytes()
    code = generated.decode()
    bump = guarded_strips(directory, code, "bump", r"nxls_inrange_\(nxls_d1_, 0\.0, 3\.0, 0,")
    typed_bump = guarded_strips(directory, code, "bump", r"nxls_tv_\(s\[0\], TV_F64\)")
    result = guarded_strips(directory, code, "update-result",
                           r"BenderTVec \*(nxls_tv\d+_) = nxls_tv_\(s\[\d+\], TV_F64\);\n"
                           r"if \(!\1\) NXLS_RETURN\(-1\);")
    assert bump == typed_bump, (exe.name, bump, typed_bump)
    assert len(bump) == len(result) == int(names), (exe.name, bump, result)
    return generated, bump, result


def probe(stderr, kind, strip, fields):
    pattern = rf"^loop-strip-{kind}probe {strip}" + "".join(rf" {field}=(\d+)" for field in fields)
    match = re.search(pattern.encode() + rb"$", stderr, re.MULTILINE)
    assert match, (strip, stderr)
    return tuple(map(int, match.groups()))


def check(work):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_PATH=str(ROOT / "lib"), BENDER_JIT="off",
               XDG_CACHE_HOME=str(work / "cache"), BENDER_NUM_THREADS="1")

    def run(*cmd, **settings):
        result = subprocess.run(cmd, env=dict(env, **settings), capture_output=True, timeout=180, cwd=ROOT)
        if result.returncode:
            raise RuntimeError(f"{cmd}: {result.returncode}\n{result.stderr.decode(errors='replace')[-4000:]}")
        assert POISON not in result.stdout and POISON not in result.stderr, (cmd, result)
        return result

    # Plain source execution in the CLI has no attached AOT executors.
    oracle = {case: run(CLI, "--no-jit", SOURCE, case).stdout
              for case in CASES}
    for case in CASES:
        if case != "invalid":
            assert oracle[case] == b"128 128\n", (case, oracle[case])

    def run_cases(exe):
        reports = {}
        for case, expected in oracle.items():
            result = run(exe, case)
            assert result.stdout == expected, (exe.name, case, expected, result.stdout, result.stderr)
            reports[case] = result.stderr
        return reports

    public_source = {}
    for name, wpo, settings in (
        ("absent", "--wpo", {}),
        ("disabled", "--wpo", {"BENDER_WPO_SPEC_NAMES": "0"}),
        ("spec-off", "--wpo", {"BENDER_WPO_SPEC": "0", "BENDER_WPO_SPEC_NAMES": "1"}),
        ("wpo-off", "--no-wpo", {"BENDER_WPO_SPEC": "1", "BENDER_WPO_SPEC_NAMES": "1"}),
        ("enabled", "--wpo", {"BENDER_WPO_SPEC": "1", "BENDER_WPO_SPEC_NAMES": "1"}),
    ):
        exe = work / name
        build = run(CLI, "build", SOURCE, wpo, "--no-pgo", "--no-jit", "--no-incremental",
                    "-o", exe, BENDER_WPO_NOTES="1", **settings)
        public_source[name], _, _ = check_emission(exe, build,
                                                   spec=name not in ("spec-off", "wpo-off"),
                                                   names=name == "enabled")
        run_cases(exe)
    assert public_source["absent"] == public_source["disabled"], "disabled names changed native.c"

    # The low-level driver does not enable Spec merely because names are on.
    exe = work / "names-only"
    aot = (CLI, "--aot", SOURCE, "--native", "--no-auto-pgo", "--no-jit")
    build = run(*aot, "-c", "-o", exe, BENDER_WPO_TVEC_BOUNDS="1",
                BENDER_WPO_SPEC_NAMES="1", BENDER_WPO_NOTES="1")
    check_emission(exe, build, spec=False, names=False)

    exe = work / "probe"
    # Use the same WPO passes as the public profile for the instrumented image.
    passes = {f"BENDER_WPO_{name}": "1" for name in
              ("TVEC_BOUNDS", "NEST", "DIRECT", "STATE", "UNBOXED", "RECURSIVE", "SCALAR", "PGO")}
    build = run(*aot, "--native-telemetry", "--ldflags", "-DBENDER_NATIVE_LOOP_STRIP_PROBE",
                "-o", exe, BENDER_WPO_SPEC="1", BENDER_WPO_SPEC_NAMES="1",
                BENDER_WPO_NOTES="1", **passes)
    _, (bump,), (result,) = check_emission(exe, build, spec=True, names=True)
    reports = run_cases(exe)

    for case, strip, hit in (("valid", bump, True), ("receiver", bump, False),
                             ("result-f64", result, True), ("result-array", result, False)):
        refused, exits, _ = probe(reports[case], "", strip, ("refused", "exits", "interrupts"))
        assert (exits > 0 if hit else refused > 0 and exits == 0), (case, reports[case])

    fields = ("active", "range-refused", "generic-active")
    active, refused, generic = probe(reports["valid"], "spec-", bump, fields)
    assert active > 0 and refused == 0 and generic == 0, reports["valid"]
    active, refused, generic = probe(reports["range"], "spec-", bump, fields)
    assert active == 0 and refused > 0 and generic > 0, reports["range"]
    print("PASS named Spec WPO: opt-in emission, native hits, guarded fallbacks, and exact VM parity")


if __name__ == "__main__":
    if platform.system() != "Darwin" or platform.machine() != "arm64":
        raise SystemExit("requires macOS arm64 and a native executor build")
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as directory:
        check(Path(directory))

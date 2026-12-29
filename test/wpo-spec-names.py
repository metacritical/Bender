"""AI-authored linked differential test for opt-in named Spec candidates."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import statistics
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "build/bender"
SOURCE = ROOT / "test/fixtures/wpo-spec-names.ben"
CASES = ("valid", "range", "receiver", "invalid", "result-f64", "result-array", "replay")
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


def time_pair(run, arms, args, expected):
    def sample(arm):
        start = time.perf_counter_ns()
        observed = run(arms[arm], *args)
        ms = (time.perf_counter_ns() - start) / 1e6
        assert observed.stdout == expected and b"loop-strip-" not in observed.stderr
        return ms

    for arm in arms:
        sample(arm)
    blocks = [{arm: sample(arm) for arm in (reversed(arms) if i % 2 else arms)} for i in range(8)]
    medians = {arm: statistics.median(b[arm] for b in blocks) for arm in arms}
    wins = sum(b["on"] < b["off"] for b in blocks)
    return dict(blocks_ms=blocks, median_ms=medians, wins=wins)


def check(work, measure=None, layouts=False, gensym_base=None):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_NO_PROFILE="1", BENDER_PATH=str(ROOT / "lib"), BENDER_JIT="off",
               XDG_CACHE_HOME=str(work / "cache"), BENDER_NUM_THREADS="1")

    def run(*cmd, **settings):
        result = subprocess.run(cmd, env=dict(env, **settings), capture_output=True, timeout=180, cwd=ROOT)
        if result.returncode:
            raise RuntimeError(f"{cmd}: {result.returncode}\n{result.stderr.decode(errors='replace')[-4000:]}")
        assert POISON not in result.stdout and POISON not in result.stderr, (cmd, result)
        return result

    if gensym_base:
        # The collector is self-contained. Load the two revisions at the
        # same relative path in independent CLIs with the same boot image.
        module = "tools/wpo/spec-candidates.ben"
        prior = run("git", "show", f"{gensym_base}:{module}").stdout
        symbols = []
        for label, source in (("base", prior), ("current", (ROOT / module).read_bytes())):
            folder = work / label
            folder.mkdir()
            (folder / "collector.ben").write_bytes(source)
            symbols.append(subprocess.check_output(
                [CLI, "--no-jit", "-e", "(import ./collector :as c :exit true) (print (gensym))"],
                cwd=folder, env=env, timeout=30))
        assert symbols[0] and symbols[0] == symbols[1], symbols
        print("PASS collector gensym parity", gensym_base, symbols[0].strip())

    # Plain source execution in the CLI has no attached AOT executors.
    oracle = {case: run(CLI, "--no-jit", SOURCE, case).stdout
              for case in CASES}
    for case in CASES:
        if case == "replay":
            assert oracle[case] == b"replay 1\n"
        elif case != "invalid":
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

    aliases = SOURCE.with_name("wpo-spec-identity.ben")
    expected = run(CLI, "--no-jit", aliases).stdout
    assert expected == b"42\n"
    for wpo in ("--no-wpo", "--production"):
        exe = work / ("identity" + wpo)
        run(CLI, "build", aliases, wpo, "--no-pgo", "--no-jit", "-o", exe, BENDER_WPO_SPEC_NAMES="1")
        assert run(exe).stdout == expected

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
    def instrument(target, ordinary, **options):
        build = run(*aot, "--native-telemetry", "--ldflags", "-DBENDER_NATIVE_LOOP_STRIP_PROBE",
                    "-o", target, BENDER_WPO_SPEC="1", BENDER_WPO_SPEC_NAMES="1",
                    BENDER_WPO_NOTES="1", BENDER_WPO_BUDGET="64", BENDER_WPO_INCREMENTAL="0",
                    **passes, **options)
        code, (arg_strip,), (ret_strip,) = check_emission(target, build, spec=True, names=True)
        assert code == ordinary, "the instrumented and ordinary executors differ"
        return code, arg_strip, ret_strip

    probe_code, bump, result = instrument(exe, public_source["enabled"])
    reports = run_cases(exe)

    for case, strip, hit in (("valid", bump, True), ("receiver", bump, False),
                             ("result-f64", result, True), ("result-array", result, False)):
        refused, exits, _ = probe(reports[case], "", strip, ("refused", "exits", "interrupts"))
        assert (exits > 0 if hit else refused > 0 and exits == 0), (case, reports[case])

    fields = ("active", "range-refused", "generic-active")
    active, refused, generic = probe(reports["valid"], "spec-", bump, fields)
    assert active > 0 and refused == 0 and generic == 0, reports["valid"]
    active, refused, generic = probe(reports["replay"], "spec-", bump, fields)
    assert active == 1 and refused == generic == 0, reports["replay"]
    active, refused, generic = probe(reports["range"], "spec-", bump, fields)
    assert active == 0 and refused > 0 and generic > 0, reports["range"]
    print("PASS named Spec WPO: opt-in emission, native hits, guarded fallbacks, and exact VM parity")
    def digest(data):
        return hashlib.sha256(data).hexdigest()

    # Keep both named predictions active. Only the receiver dispatch differs.
    if layouts:
        multi = work / "multiple"
        settings = {"BENDER_WPO_VECTOR_VARIANTS": "1"}
        build = run(CLI, "build", SOURCE, "--wpo", "--no-pgo", "--no-jit", "--no-incremental",
                    "-o", multi, BENDER_WPO_NOTES="1", BENDER_WPO_SPEC_NAMES="1", **settings)
        generated, _, _ = check_emission(multi, build, spec=True, names=True)
        assert generated != probe_code
        multi_probe = work / "multiple-probe"
        multi_code, arg_strip, ret_strip = instrument(multi_probe, generated, **settings)
        assert (arg_strip, ret_strip) == (bump, result)
        run_cases(multi)
        multi_reports = run_cases(multi_probe)
        for case in CASES:
            if case != "invalid":
                check_dispatch(multi_reports[case], result if case.startswith("result-") else bump, case)
        print("PASS named Spec layout dispatch: matching argument and return bodies, VM parity")
    if measure is None:
        return

    n = 2_000_000
    arms = ({"off": work / "enabled", "on": multi} if layouts else
            {"off": work / "disabled", "on": work / "enabled"})
    record = dict(revision=run("git", "rev-parse", "HEAD").stdout.decode().strip(),
                  compiler=run(CLI, "-v").stdout.decode().strip(), sha256=digest(CLI.read_bytes()),
                  fixture=digest(SOURCE.read_bytes()), iterations=n,
                  binaries={k: digest(exe.read_bytes()) for k, exe in arms.items()},
                  native={k: digest(v) for k, v in public_source.items()}, probe=digest(probe_code),
                  panels={})
    if layouts:
        record.update(multiple=digest(generated), multiple_probe=digest(multi_code))
    for case in ("valid", "range", "receiver", "result-f64", "result-array"):
        args = (case, str(n))
        expected = run(CLI, "--no-jit", SOURCE, *args).stdout
        assert expected == f"{n} {n}\n".encode()
        trial = run(work / "probe", *args)
        assert trial.stdout == expected
        strip = result if case.startswith("result-") else bump
        counts = dict(zip(("refused", "exits", "interrupts"),
                          probe(trial.stderr, "", strip, ("refused", "exits", "interrupts"))))
        if strip == bump:
            counts.update(zip(fields, probe(trial.stderr, "spec-", strip, fields)))
        if case in ("receiver", "result-array"):
            assert counts["refused"] > 0 and counts["exits"] == 0
        else:
            assert counts["exits"] > 0
        if case == "range":
            assert counts["range-refused"] > 0 and counts["generic-active"] > 0
        if case == "valid":
            assert counts["active"] > 0 and not counts["range-refused"]

        panel = dict(strip=strip, counts=counts)
        if layouts:
            comparison = run(multi_probe, *args)
            assert comparison.stdout == expected
            panel["dispatch"] = check_dispatch(comparison.stderr, strip, case)
        panel.update(time_pair(run, arms, args, expected))
        record["panels"][case] = panel
        print(case, panel["median_ms"], panel["wins"], counts, panel.get("dispatch", ""), flush=True)
    with measure.open("x") as stream:
        json.dump(record, stream, indent=2)
        stream.write("\n")


def check_dispatch(stderr, strip, case):
    chosen = "_ordinary" if case in ("receiver", "result-array") else ""
    counters = {}
    for suffix in ("", "_alternate", "_ordinary"):
        values = probe(stderr, "", strip + suffix, ("refused", "exits", "interrupts"))
        assert values == (0, int(chosen == suffix), 0), (case, suffix, values)
        counters[strip + suffix] = values
    return counters


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--measure", type=Path)
    parser.add_argument("--layouts", action="store_true", help="compare one and multiple layouts with names on")
    parser.add_argument("--gensym-base", help="compare collector import with this local Git revision")
    args = parser.parse_args()
    if platform.system() != "Darwin" or platform.machine() != "arm64":
        raise SystemExit("requires macOS arm64 and a native executor build")
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as directory:
        check(Path(directory), args.measure, args.layouts, args.gensym_base)

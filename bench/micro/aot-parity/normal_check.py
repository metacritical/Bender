"""AI-authored codegen, differential and scheduler proof; never reads a clock."""

import argparse
import json
import os
from pathlib import Path
import re
import struct

import fill
import normal
import small
from small_check import ROW_OFFSETS, SUITE, compare, helpers, instrument, records
from small_diag import aot, line, phase_source, sha, spawn

HERE = normal.HERE


def exact(source):
    out = instrument(helpers(source))
    for name in "abcd":
        out = small.replace_once(
            out, rf"^(    \(def {name} \(fill-randn! [^\n]+\))$", rf"""\1
    (matrix-record "prep.{name}.cache" st)
    (matrix-bytes "prep.{name}.rng" (marshal rng))""",
        )
    return small.replace_once(out, r'^    \(matrix-record "trial\.a" a\)$', """\
    (matrix-record "trial.index" [it])
    (matrix-record "trial.a" a)""")


def inspect_records(path):
    rows = list(records(path))
    found = [(key, bits) for key, bits in rows if key.startswith("prep.")]
    expected = [f"prep.{name}.{field}" for name in "abcd" for field in ("cache", "rng")]
    assert [key for key, _ in found] == expected * 1000
    indices = [struct.unpack("<d", bits)[0] for key, bits in rows if key == "trial.index"]
    assert indices == list(range(1000))
    for i, (key, bits) in enumerate(found[::2]):
        flag, _ = struct.unpack("<dd", bits)
        assert flag == (1.0 if i % 2 == 0 else 0.0), key
    assert len({bits for _, bits in found[1::2]}) == 4000
    trial_rng = [bits for key, bits in rows if key == "trial.rng"]
    assert len(trial_rng) == 1000 and trial_rng == [bits for _, bits in found[7::8]]
    assert all(sum(key == f"trace.{stage}" for key, _ in rows) == 2000
               for stage in ("gram", "square", "fourth"))
    final = dict(rows)
    assert len(final["stats.v"]) == len(final["stats.w"]) == 8000
    assert len(rows) == 23_017
    return rows


def guards(source):
    start = source.index("(defn randn-state ")
    end = source.index("(defn matmul! ", start)
    scalar = source[start:end].replace("(defn fill-randn! ", "(defn normal-stock-fill! ")
    return scalar + (HERE / "normal-prep.ben").read_text() + "\n" + (HERE / "normal-check.ben").read_text()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="new scratch directory for evidence")
    parser.add_argument("--bender", type=Path, default=normal.REPO / "build/bender")
    parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
    parser.add_argument("--native-aot", action="store_true", help="compile and run native AOT smoke proofs")
    args = parser.parse_args()
    root, bender = args.output.resolve(), args.bender.resolve()
    root.mkdir()
    normal_module, small_module = root / "normal.so", root / "small-original.so"
    normal.build_module(normal_module, args.cc)
    small.build_module(small_module, args.cc)  # Deliberately not SIMD or probe.
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_TIMESLICE="1", BENDER_NO_PROFILE="1", BENDER_NATIVE_EXECUTORS="1",
               BENDER_NATIVE_SCALAR_STRIPS="1", BENDER_NATIVE_TVEC="1",
               BENDER_NORMAL_PREP_MODULE=str(normal_module), BENDER_SMALL_MATRIX_MODULE=str(small_module),
               XDG_CACHE_HOME=str(root / "cache"))
    canonical = SUITE.read_text()
    row = spawn(["patch", "-s", "-f", "-F", "0", "-o", "-", SUITE, ROW_OFFSETS])
    for source in (canonical, row):
        for independent in (fill.transform, small.transform):
            assert normal.transform(independent(source)) == independent(normal.transform(source))
    base = small.transform(row)
    candidate = normal.transform(base)
    scripts = {
        "oracle": (exact(canonical), False),
        "normal-only": (exact(normal.transform(canonical)), False),
        "row-original-module": (exact(base), True),
        "row-normal": (exact(candidate), True),
    }
    ref = root / "oracle.bin"
    for key, (script, typed) in scripts.items():
        file, trace = root / f"{key}.ben", root / f"{key}.bin"
        file.write_text(script)
        run_env = {**env, "BENDER_SMALL_MATRIX_TRACE": str(trace)}
        if typed:
            run_env["BENDER_SMALL_MATRIX_CANDIDATE"] = "1"
        spawn([bender, file], env=run_env)
        if trace != ref:
            compare(ref, trace)

    oracle = inspect_records(ref)
    guard = root / "guard.ben"
    guard.write_text(guards(canonical))
    guard_result = line(spawn([bender, guard], env=env), "normal-guard")
    report = dict(records=len(oracle), trace_sha256=sha(ref), bender_sha256=sha(bender),
                  normal_module_sha256=sha(normal_module), original_small_module_sha256=sha(small_module),
                  guard_vm=guard_result, native_aot={})
    if args.native_aot:
        trace = root / "native-exact.bin"
        exact_binary, ids = aot(root / "row-normal.ben", root / "native-exact", bender, args.cc, env,
                                ["fill-randn!", "randmatstat"])
        spawn(exact_binary, env={**env, "BENDER_SMALL_MATRIX_TRACE": str(trace),
                                 "BENDER_SMALL_MATRIX_CANDIDATE": "1"})
        compare(ref, trace)
        report["native_aot"]["exact"] = dict(executor_ids=ids, trace_sha256=sha(trace))
        guard_binary, ids = aot(guard, root / "native-guard", bender, args.cc, env, ["fill-randn!"])
        report["native_aot"]["guard"] = dict(executor_ids=ids, result=line(
            spawn(guard_binary, env=env), "normal-guard"))
        by_tag = dict(oracle)
        expected_trace = by_tag["stats.return"] + by_tag["stats.v"] + by_tag["stats.w"]
        expected_inputs = b"".join(bits for name, bits in oracle if name in ("trial.P", "trial.Q"))
        for name, source in (("original-phases", base), ("normal-phases", candidate)):
            proof = root / name
            driver = proof.with_suffix(".ben")
            driver.write_text(phase_source(helpers(source)))
            binary, ids = aot(driver, root / (name + "-aot"), bender, args.cc, env,
                              ["fill-randn!", "randmatstat", "diag-prepare", "diag-replay"])
            stdout = spawn(binary, env={**env, "BENDER_SMALL_DIAG_PROOF": str(proof),
                                        "BENDER_SMALL_DIAG_NATIVE_IDS": ",".join(map(str, ids.values()))})
            entries = {int(k): int(v) for k, v in re.findall(r"(?m)^executor,(\d+),(\d+)$", stdout)}
            assert proof.with_suffix(".traces").read_bytes() == expected_trace
            assert proof.with_suffix(".inputs").read_bytes() == expected_inputs
            report["native_aot"][name] = dict(executor_entries={k: entries[i] for k, i in ids.items()})

    (root / "normal-proof.json").write_text(json.dumps(report, indent=2) + "\n")
    print(f"{len(oracle)} records match, 1000 actual trials, peer/captured continuation passed: {root}")


if __name__ == "__main__":
    main()

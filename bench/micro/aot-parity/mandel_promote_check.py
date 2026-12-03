"""AI-authored untimed verification of the exact-shape whole-suite AOT arm."""

import json
import runpy

from mandel_lower import ATTESTATION, BODY, differential_source, match, require
from panel_build import HERE, JULIA_SUITE, LINK_FLAGS, SUITE, hashes, replace_once, sha

CHECK = HERE / "mandel-register-check.c"
VECTOR = HERE / "vector-check"
INPUTS = [HERE / "mandel_lower.py", HERE / "mandel_promote_check.py", BODY, CHECK,
          *(VECTOR.with_suffix(ext) for ext in (".py", ".ben", ".jl", ".json"))]


def check_refusals(emitted, shape):
    edits = {
        "word": ("4294962716,1027};", "4294962716,1028};"),
        "poll": ("NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(21,",
                 "NX_EDGE(); if (bender_native_poll(0)) NX_EXIT(21,"),
        "prelude": ("#pragma STDC FP_CONTRACT OFF", "#pragma STDC FP_CONTRACT ON"),
        "descriptor": (f"{shape.tag}_mask,23,9,", f"{shape.tag}_mask,23,10,"),
        "registration": (f"&{shape.tag}_code); break;", f"&{shape.tag}_code); return 0;"),
    }
    for label, (old, new) in edits.items():
        if label in {"word", "poll", "descriptor"}:
            changed = emitted[:shape.start] + replace_once(shape.executor, old, new) + emitted[shape.stop:]
        elif label == "prelude":
            changed = replace_once(shape.prelude, old, new) + emitted[len(shape.prelude):]
        else:
            changed = replace_once(emitted, old, new)
        try:
            match(changed)
        except ValueError:
            continue
        raise ValueError(f"Mandelbrot shape gate accepted a {label} edit")
    return list(edits)


def check_entries(run):
    entries = [line for line in run["stderr"].splitlines() if line.startswith("mandel-witness-hits=")]
    require(entries == ["mandel-witness-hits=546"], f"expected 546 promoted entries, got {entries}")


def verify(root, runner, source, control, promoted, build, julia, julia_flags, installation):
    out = root / "mandel-proof"
    out.mkdir()
    original = source.parent / "suite-native/native.c"
    selected = root / promoted / "native-selective.c"
    emitted = original.read_text()
    shape = match(emitted)
    refusals = check_refusals(emitted, shape)
    extract = out / "mandel-extract.h"
    extract.write_text(differential_source(shape))
    proofs = {}
    differential = {}
    for mode, fp_flags in (("panel", []), ("strict", ["-ffp-model=strict"])):
        proof = out / f"differential-{mode}"
        runner.run(out / f"differential-{mode}-build", [
            runner.cc, *LINK_FLAGS, *fp_flags, "-DEXPECT_ACTIVE=1", "-Ibuild", "-Isrc/include",
            "-iquote", "src/core", "-I", out, CHECK, runner.archive, "-lm", "-lpthread", "-o", proof,
        ])
        trace = runner.run(out / f"differential-{mode}-run", [proof])
        counts = dict(field.split("=") for field in trace["stdout"].split())
        counts = {k: int(v) for k, v in counts.items()}
        require(counts == dict(checks=1265, scalar_entries=298, parks=450, generic_entries=967, resumed=80)
                and not trace["stderr"], f"unexpected {mode} differential counts: {trace}")
        differential[mode] = counts
        proofs[mode] = proof

    witness = runpy.run_path(str(VECTOR.with_suffix(".py")))
    vector_text = witness["source"](SUITE.read_text())
    expected = json.loads(VECTOR.with_suffix(".json").read_text())
    attested = out / "attested-native.c"
    attested.write_text(ATTESTATION + selected.read_text())
    vectors, vectors_build = runner.build_witness_driver(source, vector_text, folder=out / "vectors",
                                                         native=selected)
    attested_vectors, attested_vectors_build = runner.build_witness_driver(
        source, vector_text, folder=out / "attested-vectors", native=attested,
    )
    vector_src = vectors.parent / "driver.ben"
    require(sha(vector_src) == expected["generated_source_sha256"], "shared vector witness source changed")
    # Compare the six complete files, not just the Mandelbrot aggregate.
    for arm, argv in (("vm", [runner.vm, vector_src]), ("aot", [vectors]), ("attested", [attested_vectors])):
        dest = out / arm
        dest.mkdir()
        run = runner.run(out / f"{arm}-vectors", argv, overrides={
            "AOT_VECTOR_OUT": str(dest),
            **({"BENDER_NATIVE_EXECUTORS": "0"} if arm == "vm" else {}),
        })
        require(not run["stdout"], f"{arm}: unexpected vector output")
        if arm == "vm":
            require(not run["stderr"], "unexpected VM vector stderr")
        else:
            # This smaller driver never defines the selectively denied fill functions.
            installation(arm, run["stderr"], dict(build, refused_executor_ids={}))
            if arm == "attested":
                check_entries(run)
        require({p.name: sha(p) for p in dest.iterdir()} == expected["sha256"], f"{arm}: vector mismatch")
    for name in expected["sha256"]:
        require((out / "vm" / name).read_bytes() == (out / "aot" / name).read_bytes(),
                f"{name}: VM bytes differ from promoted AOT")
    require((out / "aot/mandel").stat().st_size == 546 * 8, "wrong Mandelbrot grid size")
    runner.run(out / "julia-vectors", [julia, *julia_flags, VECTOR.with_suffix(".jl"), JULIA_SUITE, out / "aot"])

    # Same definitions and native C as the scored arm; change only top-level
    # dispatch to call the actual mandelperf once with no benchmark clock.
    suite_text = source.read_text()
    boundaries = ("(defn mandelperf ", "# -----")
    require(witness["fragment"](suite_text, *boundaries) == witness["fragment"](SUITE.read_text(), *boundaries),
            "the actual timed mandelperf caller differs from upstream")
    call_source = replace_once(suite_text, "\n(main)\n", "\n(assert (= 14791 (mandelperf)))\n")
    caller, caller_build = runner.build_witness_driver(source, call_source, folder=out / "caller",
                                                         native=attested)
    run = runner.run(out / "caller-attestation", [caller])
    installation("mandelperf", run["stderr"], build)
    require(not run["stdout"], "unexpected output from the isolated mandelperf caller")
    check_entries(run)

    receipt = dict(
        schema=1, authorship="AI-authored untimed exact-shape Mandelbrot AOT verification",
        control=control, promoted=promoted, match=shape.metadata(), rejected_edits=refusals,
        differential=differential, mandel_grid_points=546, grid_fast_entries=546, mandelperf_fast_entries=546,
        vector_sha256=expected["sha256"], julia_vector_oracle=True,
        sha256={**{label: sha(root / arm / "suite") for label, arm in
                   (("control_suite", control), ("promoted_suite", promoted))},
                **{p.name: sha(p) for p in (runner.vm, runner.archive, original, selected, source,
                                           source.parent / "suite.c", extract, *proofs.values(), attested)},
                "vector_driver": sha(vectors), "vector_source": sha(vector_src),
                "attested_vector_driver": sha(attested_vectors),
                "caller_driver": sha(caller), "caller_source": sha(caller.parent / "driver.ben")},
    )
    receipt_path = out / "verify.json"
    receipt_path.write_text(json.dumps(receipt, indent=2) + "\n")
    return receipt, {**hashes([extract, *proofs.values(), receipt_path]), **vectors_build["sha256"],
                     **attested_vectors_build["sha256"], **caller_build["sha256"]}

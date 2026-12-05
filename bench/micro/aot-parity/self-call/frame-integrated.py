"""AI-authored, untimed proof for the integrated Fibonacci AOT path."""
import argparse
import json
import os
from pathlib import Path
import shlex
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from scratch import ROOT, SUITE, bender_fib
from timing import env, sha, write_json

SETTINGS = {"BENDER_SCHED_RUNNEXT": "0"}


def replace_once(text, old, new):
    assert text.count(old) == 1, old
    return text.replace(old, new)


def instrument(text):
    """Observe, but do not replace, the built module or any GC/poll logic."""
    marker = "/* Dedicated benchmark instrumentation is absent in normal archives. */"
    text = replace_once(text, marker, marker + """
#include "frame-probe.h"
#define NFF_COUNT(field) FF_COUNT(field)
#define NFF_POLL(f, pc) FF_POLL(f, pc, 1)
#define NFF_GATE(f, kind, phase) FF_GATE(f, kind, 1, phase)
#define NFF_CAP(capped, f, pc, kind) FF_CAP(capped, f, pc, kind)
#ifndef FIB_FRAME_EXIT_SLOTS_ONLY
#define NFF_AUDIT_MATERIALIZE 1
#endif
""")
    anchor = "#define vm_maybe_auto_suspend(COND) do { \\\n"
    text = replace_once(text, anchor, anchor + "    FF_POLL(fiber, (COND) ? pc : NULL, 0); \\\n")
    for kind, hook, args in (
        (1, "BENDER_NATIVE_PRIVATE_GATE_HOOK", "fiber, 1"),
        (2, "BENDER_NATIVE_RETURN_GC_HOOK", "fiber, 0"),
    ):
        for phase in (0, 1):
            anchor = f"{hook}({args}, {phase});"
            assert text.count(anchor) == 2
            text = text.replace(anchor, anchor + f" FF_GATE(fiber, {kind}, 0, {phase});")
    return text


def hosted(image):
    anchor = "      if (chunks_ok) {\n          /* mkimage appends"
    return replace_once(image, anchor, """      if (chunks_ok) {
          extern int fib_frame_integrated_host(BenderTable *, int, char **);
          status = fib_frame_integrated_host(chunk_env, argc, argv);
          chunks_ok = 0;
      }
""" + anchor)


def verify(out, julia, sanitize, generated=False):
    """generated: the vector arm uses the AOT-generated recursive executor
    (BENDER_NATIVE_RECURSIVE=1) instead of the pinned --native-fib-frame
    descriptor; only the production exits modes apply (no audit hooks)."""
    out.mkdir(mode=0o700, parents=True, exist_ok=False)
    build = ROOT / "build"
    target = build / "bender"
    archive = build / "libbender.a"
    archive_sha = sha(archive)
    immutable_env = {**env(), **SETTINGS, "BENDER_TOOLS": str(ROOT / "tools")}

    def run(log, cmd, *, expected=0, extra_env=None):
        p = subprocess.run(cmd, cwd=ROOT, env={**immutable_env, **(extra_env or {})}, text=True,
                           capture_output=True, timeout=240)
        (out / (log + ".stdout")).write_text(p.stdout)
        (out / (log + ".stderr")).write_text(p.stderr)
        if p.returncode != expected:
            raise RuntimeError(f"{log}: exit {p.returncode}; see {out / (log + '.stderr')}")
        return p

    source = out / "fib.ben"
    source.write_text(bender_fib() + (HERE / "frame-peer.ben").read_text())
    cc, ar = (shlex.split(os.environ.get(k, default)) for k, default in (("CC", "cc"), ("AR", "ar")))
    flags = [*cc, "-std=c99", "-O2", "-g", "-fPIC", "-fvisibility=hidden",
             "-fno-fast-math", "-ffp-contract=off", "-DBENDER_NATIVE_EXECUTORS",
             "-DBENDER_AOT_NATIVE_INIT", "-Ibuild", "-Isrc/include", "-iquote", "src/core",
             "-Isrc/conf", "-I", HERE] + (["-DFIB_GEN_DESC"] if generated else [])
    gen_env = {"BENDER_NATIVE_RECURSIVE": "1"} if generated else {}
    opt_in = [] if generated else ["--native-fib-frame"]
    libs = ["-lm", "-ldl", "-lpthread"]
    host = HERE / "frame-integrated-host.c"
    entries = {}
    for arm, extra in (("control", []), ("vector", opt_in)):
        name = "image"
        stage = out / name
        emitted = run(f"{arm}-emit", [target, "--aot", source, "--native", "--no-auto-pgo", *extra, "-c", "-o", stage],
                      extra_env=gen_env if arm == "vector" else None)
        if generated:
            assert any(l.startswith("recursive-native ") and l.endswith(" fib")
                       for l in emitted.stdout.splitlines()) == (arm == "vector"), emitted.stdout
        image = out / f"{arm}-image.c"
        image.write_bytes(stage.with_suffix(".c").read_bytes())
        driver = out / f"{arm}-hosted.c"
        # Both binaries link exactly the same original image. Independent
        # mkimage processes can order their native lookup tables differently.
        driver.write_text(hosted((out / "control-image.c").read_text()))
        native = out / f"{arm}-native.c"
        native.write_bytes((out / f"{name}-native/native.c").read_bytes())
        binary = out / arm
        run(f"{arm}-build", [*flags, driver, native, host, archive, *libs, "-o", binary])
        result = run(f"{arm}-run", [binary, arm, out / f"{arm}.bin"])
        assert json.loads(result.stdout) == {"descriptor_attached": arm == "vector"}
        assert ("native_init: fib-frame descriptor published" in result.stderr) == (bool(extra) and not generated)
        entries[arm] = (image, driver, native, binary)
    assert entries["control"][1].read_bytes() == entries["vector"][1].read_bytes()
    control, active = (out / f"{arm}.bin" for arm in entries)
    assert control.read_bytes() == active.read_bytes()
    digest = sha(active)
    assert digest == json.loads((HERE.parent / "vector-check.json").read_text())["sha256"]["fib"]

    driver, native = entries["vector"][1:3]
    audit_c = out / "trace-runtime.c"
    audit_c.write_text(instrument((build / "c/bender.c").read_text()))
    modes = {} if generated else {"audit": []}
    if sanitize:
        # Existing Bender VM intentionally uses wrapping signed arithmetic.
        modes["sanitize"] = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fwrapv"]
    # Production lazy-fill path: no hook-time materialization. Hook traces
    # omit the lazily filled result slots; every exit compares full frames.
    modes["exits"] = ["-DFIB_FRAME_EXIT_SLOTS_ONLY"]
    if sanitize:
        modes["exits-sanitize"] = [*modes["sanitize"], "-DFIB_FRAME_EXIT_SLOTS_ONLY"]
    if generated:
        modes = {m: f for m, f in modes.items() if m.startswith("exits")}
    proof_native = out / "proof-native.c"
    proof_native.write_text(("#define NRG_PROOF_COUNTS 1\n" if generated else "") + native.read_text())
    proofs = {}
    for mode, extra in modes.items():
        obj, lib, proof = out / f"{mode}.o", out / f"{mode}.a", out / mode
        audit_flags = ["-DFIB_FRAME_AUDIT", "-DFIB_FRAME_INTEGRATED", "-DBENDER_NATIVE_TELEMETRY=0"]
        run(f"{mode}-runtime", [*flags, *extra, *audit_flags, "-c", audit_c, "-o", obj])
        run(f"{mode}-archive", [*ar, "rcs", lib, obj])
        run(f"{mode}-build", [*flags, *extra, *audit_flags, driver, proof_native, host,
                             HERE / "frame-proof.c", HERE / "fib-executor.c", lib, *libs, "-o", proof])
        proof_vector = out / f"{mode}-vector.bin"
        result = run(f"{mode}-run", [proof, "proof", proof_vector])
        proofs[mode] = [json.loads(row) for row in result.stdout.splitlines()]
        assert proofs[mode][0] == {"descriptor_attached": True}
        assert sha(proof_vector) == digest

    line, = (s for s in (SUITE / "julia/perf.jl").read_text().splitlines() if s.startswith("fib(n) = "))
    lhs, rhs = line.split(" = ", 1)
    witness = out / "witness.jl"
    witness.write_text(f"const calls = Ref(0)\n{lhs} = (calls[] += 1; {rhs})\n"
                       'result = fib(20)\n@assert calls[] == 21891 && result == 6765\n'
                       'println("calls=", calls[], ",result=", result)\n')
    witness_out = run("julia-witness", [julia, "--startup-file=no", "--history-file=no", "-t1", witness])
    assert witness_out.stdout.strip() == "calls=21891,result=6765"

    # Admit a renamed clone, but not the same name with changed words, or
    # flags/arity/captures that cannot uphold the hard-coded frame contract.
    seed = bender_fib().strip()
    cases = {
        "renamed": (seed.replace("fib", "same-words"), True),
        "other_word": (seed.replace("(< n 2)", "(< n 3)"), False),
        "arity": (seed.replace("[n]", "[n &opt spare]"), False),
        "varargs": (seed.replace("[n]", "[n &]"), False),
        "captured": ("(defn wrapper [cap]\n" +
                     seed.replace("(< n 2)", "(< n cap)") + "\n  fib)\n", False),
    }
    if generated:  # the generator is shape-general: a changed literal stays eligible
        cases["other_word"] = (cases["other_word"][0], True)
    for label, (body, admitted) in cases.items():
        src = out / f"{label}.ben"
        src.write_text(body + "\n")
        if generated:
            result = run(label, [target, "--aot", src, "--native", "--no-auto-pgo", "-c", "-o",
                                 out / f"try-{label}"], extra_env=gen_env)
            assert any(l.startswith("recursive-native ") for l in result.stdout.splitlines()) == admitted, label
            continue
        result = run(label, [target, "--aot", src, "--native", "--no-auto-pgo", "--native-fib-frame",
                             "-c", "-o", out / f"try-{label}"], expected=0 if admitted else 1)
        if not admitted:
            assert "no matching verified ten-word definition" in result.stderr
    assert sha(archive) == archive_sha
    return dict(authorship="AI-authored untimed integrated frame proof under user direction",
                executor="generated" if generated else "pinned",
                vector_inputs=21, vector_sha256=digest, julia_witness=witness_out.stdout.strip(),
                differential=proofs, emitter_cases={k: v[1] for k, v in cases.items()},
                same_archive=dict(sha256=archive_sha, control_descriptor_attached=False,
                                  opt_in_descriptor_attached=True, same_hosted_image_c=True),
                hashes={f"{arm}_{kind}": sha(path) for arm, paths in entries.items()
                        for kind, path in zip(("image", "hosted_image", "native", "binary"), paths)})


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("out", type=Path)
    p.add_argument("--julia", default="julia")
    p.add_argument("--sanitize", action="store_true")
    p.add_argument("--generated", action="store_true",
                   help="prove the AOT-generated recursive executor instead of the pinned descriptor")
    args = p.parse_args()
    result = verify(args.out.resolve(), args.julia, args.sanitize, args.generated)
    write_json(args.out / "verify.json", result)
    print(json.dumps(result, indent=2))

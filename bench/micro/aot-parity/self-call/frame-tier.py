"""AI-authored opt-in frame-tier falsifier; no shipped source is patched."""
import argparse
import json
import os
from pathlib import Path
import platform
import shlex
import statistics
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from scratch import ROOT, SUITE, admit_fib_lds, bender_fib
from timing import counter_free, env, sha, write_json

ARMS = ("vm", "aot", "frame", "old")
# Balanced launch positions and adjacent first-order carryover for four arms.
ORDERS = ((0, 1, 3, 2), (1, 2, 0, 3), (2, 3, 1, 0), (3, 0, 2, 1))
SETTINGS = {"BENDER_SCHED_RUNNEXT": "0"}
ARTIFACTS = dict(source="fib.ben", stock_image="image.c", hosted_image="image-host.c",
                 emitted_native="image-native/native.c", timing_archive="timing-runtime.a",
                 audit_archive="audit-runtime.a", timing_binary="timing", audit_binary="audit")


def command(argv, **kwargs):
    return subprocess.run(argv, cwd=ROOT, env={**env(), **SETTINGS, "BENDER_TOOLS": str(ROOT / "tools")},
                          text=True, check=True, timeout=180, **kwargs)


def output(*argv):
    return command(argv, stdout=subprocess.PIPE).stdout


def replace(text, before, after, count=1):
    assert text.count(before) == count, before
    return text.replace(before, after)


def scratch_runtime(stock):
    # All edits below are to the disposable amalgamation; refuse shifted
    # anchors rather than alter normal build files or widen the registry.
    text = admit_fib_lds(stock)
    text = replace(text, "if (n != &fib_code || i != 0 || d->environments_length != 0) return 0;",
                   """extern const BenderNativeCode fib_frame_code;
                if ((n != &fib_code && n != &fib_frame_code) ||
                        i != 0 || d->environments_length != 0) return 0;""")
    poll = "#define vm_poll_condition(COND) ((COND) && (bender_atomic_load_relaxed(&bender_vm.auto_suspend) || \\\n"
    poll += "            (bender_vm.quantum && --bender_vm.quantum_remaining <= 0)))"
    text = replace(text, poll, poll.replace("vm_poll_condition(COND)", "vm_poll_at(V, COND)")
                   .replace("bender_vm.", "(V)->") +
                   '\n#define vm_poll_condition(COND) vm_poll_at((&bender_vm), (COND))\n#include "frame-probe.h"')
    start = text.index("BENDER_API int bender_native_gc_due(void) {")
    stop = text.index("\n}", start) + 2
    stock_gc = text[start:stop]
    shared = stock_gc.replace("BENDER_API int bender_native_gc_due(void)",
                              "static inline __attribute__((always_inline))\n"
                              "int fib_frame_gc_due(BenderVM *v, BenderFiber *mcf_)")
    shared = shared.replace('BenderFiber *mcf_ = bender_vm.fiber; ', "").replace("bender_vm.", "v->")
    text = replace(text, stock_gc, shared + """
BENDER_API int bender_native_gc_due(void) {
    BenderVM *v = &bender_vm;
    return fib_frame_gc_due(v, v->fiber);
}""")
    trampoline = ("BENDER_HOT static BenderNativeStep bender_native_trampoline"
                  "(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {\n")
    text = replace(text, trampoline, '#include "frame-executor.inc"\n' +
                   trampoline + """    if (d->native_code == &fib_frame_code)
        return fib_frame_execute(f, d, pc);
""")
    # Trace only real, taken call polls. This callback is compiled away from
    # every arm of the timing archive; it does not implement the poll itself.
    anchor = "#define vm_maybe_auto_suspend(COND) do { \\\n"
    text = replace(text, anchor, anchor + "    FF_POLL(fiber, (COND) ? pc : NULL, 0); \\\n")
    for kind, name, args, count in (
            (1, "BENDER_NATIVE_PRIVATE_GATE_HOOK", "fiber, 1", 2),
            (2, "BENDER_NATIVE_RETURN_GC_HOOK", "fiber, 0", 2),
            (2, "BENDER_NATIVE_RETURN_GC_HOOK", "f, 1", 1)):
        for phase in (0, 1):
            anchor = f"{name}({args}, {phase});"
            f, native = ("f", 1) if args == "f, 1" else ("fiber", 0)
            text = replace(text, anchor, anchor + f" FF_GATE({f}, {kind}, {native}, {phase});", count)
    old_poll = "        if (bender_native_poll(1)) return 2;"
    text = replace(text, old_poll, "        FF_POLL(fiber, callpc, 1);\n" + old_poll)
    return text


def prepare(out):
    if platform.system() != "Darwin" or platform.machine() != "arm64":
        raise SystemExit("requires Apple arm64, Clang and the static integrated AOT build")
    out.mkdir(mode=0o700, parents=True, exist_ok=False)
    source = out / "fib.ben"
    source.write_text(bender_fib() + (HERE / "frame-peer.ben").read_text())
    # Shared witness evaluates untouched vendored Julia; no Julia timing.
    fib_jl, = (s for s in (SUITE / "julia/perf.jl").read_text().splitlines() if s.startswith("fib(n) = "))
    lhs, rhs = fib_jl.split(" = ", 1)
    (out / "witness.jl").write_text(
        f"const calls = Ref(0)\n{lhs} = (calls[] += 1; {rhs})\n"
        'result = fib(20)\n@assert calls[] == 21891 && result == 6765\n'
        'println("calls=", calls[], ",result=", result)\n')
    image = out / "image"
    with (out / "build.log").open("w") as log:
        def run(argv):
            command(argv, stdout=log, stderr=subprocess.STDOUT)
        run([ROOT / "build/bender", "--aot", source, "--native", "--no-auto-pgo", "-c", "-o", image])
        cimage = image.with_suffix(".c")
        init = "      native_init(env);"
        host = "      if (chunks_ok) {\n          /* mkimage appends"
        private_image = replace(cimage.read_text(), init,
                                '      if (argc < 2 || strcmp(argv[1], "vm")) native_init(env);')
        private_image = replace(private_image, host, """      if (chunks_ok) {
          extern int fib_frame_host(BenderTable *, int, char **);
          status = fib_frame_host(chunk_env, argc, argv);
          chunks_ok = 0;
      }
""" + host)
        (out / "image-host.c").write_text(private_image)
        assert "native-skip 1 fib unhandled op lds" in (out / "build.log").read_text()
        native = out / "image-native/native.c"
        manifest = out / "image-native/native-executors.txt"
        assert all(not line.endswith(" fib") for line in manifest.read_text().splitlines())
        cc, ar = (shlex.split(os.environ.get(key, default)) for key, default in (("CC", "cc"), ("AR", "ar")))
        common = [*cc, "-std=c99", "-O2", "-g", "-fPIC", "-fvisibility=hidden",
                  "-fno-fast-math", "-ffp-contract=off", "-DBENDER_NATIVE_EXECUTORS",
                  "-DBENDER_NATIVE_TELEMETRY=0", "-DBENDER_AOT_NATIVE_INIT",
                  "-Ibuild", "-Isrc/include", "-Isrc/core", "-Isrc/conf", f"-I{HERE}"]
        text = scratch_runtime((ROOT / "build/c/bender.c").read_text())
        for variant, audit in (("timing", False), ("audit", True)):
            c = out / f"{variant}-runtime.c"
            c.write_text(text if audit else counter_free(text))
            flags = ["-DFIB_FRAME_AUDIT"] if audit else ["-DBENDER_FIB_NO_PROBE"]
            obj, archive = out / f"{variant}-runtime.o", out / f"{variant}-runtime.a"
            run([*common, *flags, "-c", c, "-o", obj])
            run([*ar, "rcs", archive, obj])
            proof = [HERE / "frame-proof.c"] if audit else []
            run([*common, *flags, out / "image-host.c", native, HERE / "frame-driver.c",
                 HERE / "fib-executor.c", *proof, archive, "-lm", "-ldl", "-lpthread",
                 "-o", out / variant])
    write_json(out / "prepared.json", dict(
        authorship="AI-authored opt-in static AOT experiment", base_revision=output("git", "rev-parse", "HEAD").strip(),
        host=output("sysctl", "-n", "hw.model").strip(), os=platform.platform(),
        compiler=output(*cc, "--version").splitlines()[0],
        optimizer="-O2 -fno-fast-math -ffp-contract=off",
        settings={"BENDER_NATIVE_EXECUTORS": "1", "BENDER_NO_PROFILE": "1", **SETTINGS},
        stock_fib_executor=False, emitted_executor_manifest=manifest.read_text().splitlines(),
        hashes={key: sha(out / name) for key, name in ARTIFACTS.items()}))


def verified_artifacts(out):
    prepared = json.loads((out / "prepared.json").read_text())
    for key, name in ARTIFACTS.items():
        assert sha(out / name) == prepared["hashes"][key], name
    return prepared


def verify(out):
    prepared = verified_artifacts(out)
    evidence = {}
    for arm in ARMS:
        assert output(out / "timing", arm, "once").splitlines() == ["result,6765"]
        entries, result = output(out / "audit", arm, "once").splitlines()
        assert result == "result,6765"
        counts = json.loads(entries)
        assert counts["arm"] == arm and (counts["entries"] > 0) == (arm in ("frame", "old"))
        evidence[arm] = counts
    proof = [json.loads(line) for line in output(out / "audit", "frame", "prove", out / "vector.bin").splitlines()]
    digest = sha(out / "vector.bin")
    assert digest == json.loads((HERE.parent / "vector-check.json").read_text())["sha256"]["fib"]
    witness = output("julia", "--startup-file=no", "--history-file=no", "-t1", out / "witness.jl").strip()
    assert witness == "calls=21891,result=6765"
    # Bind the attestation to the *counter-free timing binary*, not just the
    # parallel instrumented build. Stop at the actual executor on an untimed
    # invocation of the same caller; debug time is never measured.
    body_line, = (i for i, line in enumerate((HERE / "frame-executor.inc").read_text().splitlines(), 1)
                  if line.strip() == "s[2] = yes;")
    backtrace = output("lldb", "--batch", "-o", "settings set target.disable-aslr false",
                       "-o", "settings set target.env-vars BENDER_NATIVE_EXECUTORS=1 BENDER_NO_PROFILE=1",
                       "-o", "breakpoint set -n once -i 1", "-o", "run frame warm 1 1",
                       "-o", "bt 6", "-o", f"breakpoint set -f frame-executor.inc -l {body_line}",
                       "-o", "continue", "-o", "bt 6", out / "timing")
    (out / "timing-attestation.txt").write_text(backtrace)
    # The native stack swap intentionally breaks the backtrace chain. Stop
    # first in the sampled caller, then in the accepted body on its fiber.
    assert "stop reason = breakpoint 1.1" in backtrace and "`once" in backtrace and "fib_frame_host" in backtrace
    assert "stop reason = breakpoint 2.1" in backtrace and "`fib_frame_execute" in backtrace, backtrace
    asm = output("otool", "-tvV", out / "timing")
    candidate = asm.split("_fib_frame_execute:\n", 1)[1].split(":\n", 1)[0].rsplit("\n", 1)[0]
    (out / "candidate-assembly.txt").write_text(candidate + "\n")
    branch_calls = [line.split()[-1] for line in candidate.splitlines() if "\tbl\t" in line]
    assert branch_calls and set(branch_calls) == {"_fib_frame_collect"}, branch_calls
    assert candidate.count("\tblr\t") == 1  # TLS resolution in the prologue
    write_json(out / "verification.json", dict(
        prepared=prepared, vector_inputs=21, vector_sha256=digest, julia_witness=witness,
        same_caller_audit=evidence, proof=proof,
        timing_binary_sample_caller_and_executor_breakpoints=True, candidate_direct_calls=sorted(set(branch_calls)),
        candidate_assembly_sha256=sha(out / "candidate-assembly.txt")))
    print(json.dumps(dict(proof=proof, same_caller_audit=evidence), indent=2))


def measure(out, blocks, warmups, samples):
    assert blocks == 8 and min(warmups, samples) > 0
    dest = out / "receipt.json"
    if dest.exists():
        raise FileExistsError(dest)
    evidence = json.loads((out / "verification.json").read_text())
    assert evidence["prepared"] == verified_artifacts(out)
    rows = []
    for i in range(blocks):
        order = [ARMS[j] for j in ORDERS[i % len(ORDERS)]]
        row = dict(order=order, batch_median_ns={})
        for arm in order:
            lines = output(out / "timing", arm, "warm", str(warmups), str(samples)).splitlines()
            times = [int(ns) for tag, ns, value in (line.split(",") for line in lines)
                     if tag == "sample" and value == "6765"]
            assert len(times) == len(lines) == samples and min(times) > 0
            row["batch_median_ns"][arm] = statistics.median(times)
        rows.append(row)
    medians = {a: statistics.median(row["batch_median_ns"][a] for row in rows) / 1000 for a in ARMS}
    paired = {}
    for ref in ("vm", "aot", "old"):
        ratios = [b["batch_median_ns"]["frame"] / b["batch_median_ns"][ref] for b in rows]
        paired[ref] = dict(wins=sum(r < 1 for r in ratios), median_ratio=statistics.median(ratios))
    gate = paired["vm"]["wins"] >= 7 and paired["vm"]["median_ratio"] <= 0.85
    write_json(dest, dict(**evidence, n=20, quantum=200, blocks=blocks, warmups=warmups,
                         samples=samples, timed_scope="bender_continue and quantum resumes, excluding fiber setup",
                         warm=rows, warm_median_us=medians, paired=paired,
                         triage_bar=dict(min_vm_wins=7, max_vm_paired_median_ratio=0.85), passes_triage=gate))
    print(json.dumps(dict(warm_median_us=medians, paired=paired, passes_triage=gate), indent=2))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("phase", choices=("prepare", "verify", "measure"))
    p.add_argument("directory", type=Path)
    p.add_argument("--blocks", type=int, default=8)
    p.add_argument("--warmups", type=int, default=12)
    p.add_argument("--samples", type=int, default=40)
    args = p.parse_args()
    out = args.directory.resolve()
    if args.phase == "measure":
        measure(out, args.blocks, args.warmups, args.samples)
    else:
        globals()[args.phase](out)

"""AI-authored pi-sum diagnostic: bracket same-fiber queue turns and exact compares."""
import argparse
import json
import math
from pathlib import Path
import runpy
import subprocess

HERE = Path(__file__).resolve().parent
matched = runpy.run_path(str(HERE / "run.py"))
REPO = matched["REPO"]


def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"probe site changed: {old}")
    return text.replace(old, new)


def replace_turn_site(text, old, new):
    # Modern standalone amalgamations contain a second, build-guarded
    # expansion of the ordinary turn body. Older receipts had only one.
    expected = 2 if "BenderFiber *bender_run_root_turns(int drive)" in text else 1
    if text.count(old) != expected:
        raise ValueError(f"scheduler turn site changed: {old}")
    return text.replace(old, new)


def phase_sites(src, generated):
    src = replace_once(src, "BenderFiber *bender_loop1(void) {",
                       '#define PI_PHASE_RUNTIME\n#include "resume-phases.h"\nBenderFiber *bender_loop1(void) {')
    for site, phase in (("static BenderSignal run_vm(BenderFiber *fiber, Bender in) {", "PI_DISPATCH"),
                        ("sig = run_vm(fiber, fiber->in_value);", "PI_UNWIND")):
        src = replace_once(src, site, site + f"\nPI_PHASE({phase});")
    # This fixture emits one frame executor. Fail if the selected code shape changes.
    generated = '#include "resume-phases.h"\n' + generated
    site = "Bender *s = f->data + f->frame;"
    generated = replace_once(generated, site, site + "\nPI_PHASE(PI_EXECUTOR);")
    site = "{ /* Unboxed scalar strip at an original bytecode loop header. */"
    generated = replace_once(generated, site, site + "\nPI_PHASE(PI_GUARDS);")
    site = "for (; nxss_done_ < nxss_count_; ++nxss_done_) {"
    generated = replace_once(generated, site, "PI_PHASE(PI_BODY);\n" + site)
    site = "if (nxss_done_ < nxss_cap_) {"
    generated = replace_once(generated, site, "PI_PHASE(PI_PUBLISH);\n" + site)
    site = "#define NX_EXIT(K,R) do {"
    generated = replace_once(generated, site, site + " PI_PHASE(PI_VM_RETURN);")
    return src, generated


def handoff_sites(src):
    # The trampoline swap runs on the fiber; caller_ctx's swap runs on the
    # caller. Each returns in a different turn from the one that called it.
    sites = (
        ("BenderFiber *bender_loop1(void) {", '#include "handoff-profile.h"\n', "\nhandoff_mark(LOOP_ENTER);"),
        ("bender_schedule_signal(task.fiber, bender_wrap_nil(), BENDER_SIGNAL_OK);", "", "\nhandoff_mark(REQUEUED);"),
        ("bender_fiber_ctx_swap(caller_ctx, &fiber->ctx);", "handoff_mark(SWAP_IN);\n", "\nhandoff_mark(ON_CALLER);"),
        ("BenderTryState tstate;\n        sig = bender_try(&tstate);", "handoff_mark(ON_FIBER);\n", ""),
        ("sig = run_vm(fiber, fiber->in_value);", "handoff_mark(VM_ENTER);\n", "\nhandoff_mark(VM_RETURN);"),
        ("bender_vm.fiber = tr_resumer;", "", "\nhandoff_mark(SWAP_OUT);"),
    )
    for site, before, after in sites:
        replace = replace_turn_site if site.startswith("bender_schedule_signal(task.fiber") else replace_once
        src = replace(src, site, before + site + after)
    return src


def handoff_measurements(stderr):
    line, = [s for s in stderr.splitlines() if s.startswith("handoff ")]
    _, interrupts, attempted, empty, *pairs = line.split()
    labels = ("return_to_requeue", "requeue_to_loop", "loop_to_resume", "resume_setup",
              "switch_in", "try_setup", "publish_restore", "switch_out", "resume_finish")
    if len(pairs) != 2 * len(labels) or int(attempted) != int(interrupts) // 29:
        raise ValueError(f"inactive handoff probe: {line}")
    counts = dict(zip(labels, map(int, pairs[::2])))
    times = dict(zip(labels, map(float, pairs[1::2])))
    # Reject double/missing samples, including an unexpected control-flow
    # path. A few samples spanning program startup/exit can be ineligible.
    if not (int(attempted) - 10 <= sum(counts.values()) <= int(attempted)
            and min(counts.values()) > 700 and all(math.isfinite(v) and v > 0 for v in times.values())):
        raise ValueError(f"incomplete handoff observations: {line}")
    return dict(interrupts=int(interrupts), attempted=int(attempted), counts=counts,
                ns_per_sample=times, empty_pair_ns=float(empty))


def run(root, phases, handoff=False):
    root.mkdir(mode=0o700, parents=True, exist_ok=False)
    matched["prepare"](root)
    matched["build"](root, "strips", True)
    original = REPO / "build/c/bender.c"
    src = original.read_text()
    executor = root / "strips-native/native.c"
    if handoff:
        src = handoff_sites(src)
    elif phases:
        src, generated = phase_sites(src, executor.read_text())
        executor = root / "profile-executor.c"
        executor.write_text(generated)
    else:
        site = "/* VM region re-entry validation for a definition with a descriptor set:"
        src = replace_once(src, site, '#include "turn-profile.h"\n' + site)
        call = ("native_structure_matches(d, n, proof)" if "NativeOpcodeProof" in src
                else "native_structure_matches(d, n)")
        old = "if (!" + call + ") { d->native_inline_epoch = 0; return 0; }"
        src = replace_once(src, old, """
    uint64_t start = measure_turns ? mach_absolute_time() : 0;
    int matches = """ + call + """;
    if (measure_turns) {
        compare_ticks += mach_absolute_time() - start;
        compare_count++;
    }
    if (!matches) { d->native_inline_epoch = 0; return 0; }""")
    resume = "BenderSignal sig = bender_continue_signal(task.fiber, task.value, &res, task.sig);"
    guard = "" if phases or handoff else "if (measure_turns) "
    src = replace_turn_site(src, resume, guard + "before_resume(task.fiber);\n" + resume +
                       "\n" + guard + "after_resume(task.fiber, sig);")
    runtime = root / "runtime.c"
    runtime.write_text(src)
    obj = root / "runtime.o"
    binary = root / "turn-profile"
    builds = [["cc", "-O2", "-std=c99", "-fPIC", "-fvisibility=hidden", "-DBENDER_NATIVE_EXECUTORS",
               "-I", HERE, "-Isrc/include", "-Isrc/conf", "-c", runtime, "-o", obj],
              ["cc", "-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
               "-DBENDER_AOT_NATIVE_INIT", "-Ibuild", "-Isrc/include", root / "strips.c",
               "-I", HERE, executor, obj, "-lm", "-lpthread", "-ldl", "-o", binary]]
    for cmd in builds:
        subprocess.run(cmd, cwd=REPO, check=True)
    rows = []
    env = matched["env"]()
    env.pop("PI_MEASURE_TURNS", None)
    env.pop("PI_PROFILE", None)
    for block in range(8):
        pair = {}
        for on in ((True, False) if block % 2 else (False, True)):
            p = subprocess.run([binary], cwd=REPO, env=dict(env, **({"PI_MEASURE_TURNS": "1"} if on else {})),
                               text=True, capture_output=True, check=True)
            samples = [s.split() for s in p.stdout.splitlines() if s.startswith("pi ")]
            if len(samples) != 7 or any(v != matched["EXPECTED"] for _, v, _ in samples):
                raise ValueError(f"bad pi-sum output: {p.stdout}")
            ms = [float(t) for _, _, t in samples]
            if not all(math.isfinite(t) and t > 0 for t in ms):
                raise ValueError(f"invalid time: {ms}")
            result = {"kernel_ms": ms}
            if on and handoff:
                result.update(handoff_measurements(p.stderr))
            elif on and phases:
                line, = [s for s in p.stderr.splitlines() if s.startswith("phases ")]
                _, observed, samples, strips, *ns = line.split()
                labels = "resume dispatch executor guards body publish vm_return unwind".split()
                if len(ns) != len(labels) or not (int(observed) // 29 - 10 <= int(samples) <= int(observed) // 29
                                                   and int(samples) > 6000 and int(strips) >= int(samples)):
                    raise ValueError(f"inactive phase probe: {line}")
                result.update(observed=int(observed), samples=int(samples), strips=int(strips),
                              ns_per_sample=dict(zip(labels, map(float, ns))))
            elif on:
                line, = [s for s in p.stderr.splitlines() if s.startswith("turns ")]
                _, turns, turn_ms, compares, compare_ms, empty_ms = line.split()
                if int(turns) < 200000 or int(compares) < 200000:
                    raise ValueError(f"inactive probe: {line}")
                result.update(turns=int(turns), turn_ms=float(turn_ms), compares=int(compares),
                              compare_ms=float(compare_ms), empty_pair_ms=float(empty_ms))
            pair["on" if on else "off"] = result
        rows.append(pair)
    header = "handoff-profile.h" if handoff else "resume-phases.h" if phases else "turn-profile.h"
    receipt = {"authorship": "AI-authored same-image diagnostic", "builds": [list(map(str, c)) for c in builds],
               "hashes": {str(p): matched["digest"](p) for p in (original, runtime, binary, executor, HERE / header)},
               "pairs": rows}
    (root / "turns.json").write_text(json.dumps(receipt, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="new scratch directory")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--phases", action="store_true", help="sample VM and executor phases on every 29th same-fiber turn")
    mode.add_argument("--handoff", action="store_true", help="sample one scheduler or stack-switch interval per 29 interrupts")
    args = parser.parse_args()
    run(args.directory.resolve(), args.phases, args.handoff)

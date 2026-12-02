#!/usr/bin/env python3
"""AI-authored untimed differential for the exact private reciprocal-squares JIT unit."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import runpy
import shutil
import struct
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
BUILD = REPO / "build"
REPLAY = runpy.run_path(str(HERE.parent / "reduction-replay/run.py"))
ONCE = runpy.run_path(str(HERE.parents[1] / "pi-sum/turn-profile.py"))["replace_once"]
CLANG = "/usr/bin/clang"
BASE = "890c8860805fb431b00a6276c9b68ab8ccb308c8"
PUBLISHED_BASE = "20cdf77a5efd8e0b22c9e25b7791034cef72cf9b"
EXACT_UNIT = "81e0192c5e620682ce852675e494a9b8c59e5e63678ebc8bd97fe22b88d86d47"

FIELDS = """vm_entries trampoline_entries switch_in switch_out physical_parks carry_parks trampoline_parks
    parks epoch_proofs refused_peer refused_timer refused_interrupt refused_fair injected acked peer_seen
    epochs wakes runs fair_rollovers actual_validations collected failed_validation restored_word""".split()
UNIT_FIELDS = "entries edges fallbacks ops vmexits conts retries".split()


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def sha(value):
    return hashlib.sha256(value.read_bytes() if isinstance(value, Path) else value).hexdigest()


def replay_base(env):
    for base in (PUBLISHED_BASE, BASE):
        diff = subprocess.run(["git", "diff", "--quiet", base, "--", "src", "tools", "Makefile"],
                              env=env, cwd=REPO, capture_output=True, timeout=90)
        if diff.returncode == 0:
            return base
    raise RuntimeError("replay requires unchanged runtime and emitter sources from 20cdf77a5 or 890c88608")


def runtime(src, *, timed=False, base=BASE):
    require(base in (BASE, PUBLISHED_BASE) and (not timed or base == BASE), "unsupported runtime base")
    published = base == PUBLISHED_BASE
    if published:
        for anchor in ("static pthread_mutex_t nv2_lock = PTHREAD_MUTEX_INITIALIZER;",
                       "static NativeV2Record *nv2_records;", "static NativeV2Private *nv2_privates;",
                       "static NativeV2Attachment *nv2_attachments;",
                       "static BENDER_THREAD_LOCAL BenderNativeActivationV2 *nv2_top;"):
            require(src.count(anchor) == 1, f"unexpected published v2 registry anchor: {anchor}")
        require("bender_native_v2_attachment_fast_count" not in src and
                "bender_native_activation_v2_switch" not in src and
                "bender_native_activation_v2_try(" not in src,
                "unexpected active v2 runtime on the published base")
    validate = """#if defined(BENDER_NATIVE_EXECUTORS) && (defined(__GNUC__) || defined(__clang__))
__attribute__((noinline))
#endif
int bender_native_revalidate(BenderFuncDef *d) {"""
    src = ONCE(src, validate, """
static BenderFiber *qt_target;
static BenderFuncDef *qt_def;
""" + ("" if timed else "static unsigned qt_actual_validations;\n") + validate)
    if not timed:
        anchor = "d->native_verified_epoch == bender_vm.native_epoch)\n        return 1;\n"
        src = ONCE(src, anchor, anchor + "    if (qt_target && d == qt_def) ++qt_actual_validations;\n")
    header = "BenderFiber *bender_loop1(void) {"
    src = ONCE(src, header, """
#include "probe.h"
#if defined(BENDER_ROOT_TURN_REUSE) || defined(BENDER_NO_INTERPRETER_INTERRUPT)
#error This fixed experiment uses the ordinary unbounded event driver and 200-credit quanta.
#endif
typedef char QuietCreditMustMatch[(BENDER_QUANTUM_BUDGET == QT_CREDIT) ? 1 : -1];
#ifndef QT_TIMED
static unsigned qt_vm_entries, qt_trampoline_entries, qt_switch_in, qt_switch_out;
static unsigned qt_fair_rollovers;
#endif
static int qt_trampoline_resume(BenderFiber *f);
static void qt_select(BenderTask task);
static void qt_return(BenderFiber *f, BenderSignal sig);
""" + header)
    stmt = "BenderSignal sig = bender_continue_signal(task.fiber, task.value, &res, task.sig);"
    require(src.count(stmt) == 2, "unexpected event driver source")
    src = src.replace(stmt, f"qt_select(task);\n        {stmt}\n        qt_return(task.fiber, sig);", 1)
    anchor = "bender_fiber_set_status(fiber, sig);\n        /* Hand control back"
    src = ONCE(src, anchor, """bender_fiber_set_status(fiber, sig);
        if (sig == BENDER_SIGNAL_INTERRUPT && qt_trampoline_resume(fiber)) continue;
#ifndef QT_TIMED
        if (fiber == qt_target) ++qt_switch_out;
#endif
        /* Hand control back""")
    if not timed:
        stmt = "bender_sched_tick = 0;\n            if (bender_probe_now_ns()"
        require(src.count(stmt) == 2, "unexpected fairness rollover source")
        src = src.replace(stmt, "if (qt_target) ++qt_fair_rollovers;\n            " + stmt, 1)
        for anchor, point, counter in (
            ("static BenderSignal run_vm(BenderFiber *fiber, Bender in) {", "fiber", "qt_vm_entries"),
            ("static BenderNativeStep bender_native_trampoline(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {",
             "f", "qt_trampoline_entries"),
        ):
            src = ONCE(src, anchor, f"{anchor}\n    if ({point} == qt_target) ++{counter};")
        switch = "bender_fiber_ctx_swap(caller_ctx, &fiber->ctx);"
        src = ONCE(src, switch, "if (fiber == qt_target) ++qt_switch_in;\n    " + switch)
        # The fixed unit never calls swap-suspend; count that actual switch if it ever does.
        swap = "bender_fiber_ctx_swap(&fiber->ctx, fiber->resume_ctx);"
        require(src.count(swap) == 2, "unexpected fiber switch sites")
        src = src.replace(swap, "if (fiber == qt_target) ++qt_switch_out;\n    " + swap, 1)
    return src + ('\n#define QT_PUBLISHED_BASE 1\n' if published else '\n') + '#include "runtime.inc"\n'


def executor(unit, *, timed=False):
    require(sha(unit) == EXACT_UNIT, f"the emitted C changed; review the proof before reuse: {sha(unit)}")
    src = unit.decode()
    if timed:
        src = '#include "probe.h"\n#define QT_TIMED 1\n#define BENDER_NATIVE_TELEMETRY 0\n' + src
    else:
        src = '#include "probe.h"\n#define BENDER_NATIVE_RETIRE_CENSUS 1\n' + src
        src = ONCE(src, "static BenderNativeStep nx_1(", "static BENDER_THREAD_LOCAL uint64_t qt_retries;\n"
                   "static BenderNativeStep nx_1(")
        src = ONCE(src, "L9:;\nNX_TICK();", "L9:;\nqt_before_retry(f, ++qt_retries);\nNX_TICK();")
    poll = "if (bender_native_poll_visible(&nxss_view_, 1)) NX_EXIT(9,BENDER_NATIVE_INTERRUPT);"
    src = ONCE(src, poll, """int32_t qt_before = *nxss_view_.remaining;
#ifndef QT_TIMED
  qt_before_last(f);
#endif
  if (bender_native_poll_visible(&nxss_view_, 1)) {
      /* Normal strip stores are already complete. Set the trampoline's
       * in/out PC; qt_terminal commits it to the real frame. */
      *pc = d->bytecode + QT_LATCH;
      /* No reservation or borrowed view survives the logical turn. */
      nxss_view_ = (BenderNativePollView){0};
      NX_FLUSH();
      if (!qt_terminal(f, d, *pc, qt_before)) NX_EXIT(9,BENDER_NATIVE_INTERRUPT);
      /* Execute exactly L9's original retry: edges, ops, and one credit.
       * The generic L9 has no retire-census increment; neither does this.
       * Do not count a physical NX_ENTRY: this activation never exited. */
#ifndef QT_TIMED
      qt_before_retry(f, ++qt_retries);
#endif
      NX_TICK();
      NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(9,BENDER_NATIVE_INTERRUPT);
      if (!bender_native_poll_view(1u, sizeof nxss_view_, &nxss_view_) ||
          !nxss_view_.auto_suspend || !nxss_view_.quantum || !nxss_view_.remaining) goto nxss_generic_2_;
      continue;
  }""")
    src += REPLAY["EXPORT"].decode()
    if timed:
        return src.encode()
    return (src + """
__attribute__((visibility("default"))) const QuietUnitStats *quiet_unit_stats(void) {
    static BENDER_THREAD_LOCAL QuietUnitStats v;
    v = (QuietUnitStats){.edges = nx_1_edges, .fallbacks = nx_1_fallbacks, .ops = nx_1_ops,
                         .vmexits = nx_1_vmexits, .conts = nx_1_conts, .retries = qt_retries};
    for (unsigned i = 0; i < QT_WORDS; ++i) {
        if (nx_1_retired_overflow[i]) abort();
        v.retired[i] = nx_1_retired[i];
    }
    return &v;
}
""").encode()


def parse(raw):
    parks, summary = [], {}
    for line in raw.decode().splitlines():
        label, *fields = line.split()
        if label == "park":
            require(len(fields) == 34, "unexpected logical park schema")
            parks.append(fields)
        elif label == "counts":
            summary.update(zip(FIELDS, map(int, fields), strict=True))
        elif label == "unit":
            summary["unit"] = dict(zip(UNIT_FIELDS, map(int, fields[:7]), strict=True))
            summary["unit"]["retired"] = list(map(int, fields[7:]))
        elif label == "answer":
            summary.update(result=fields[0], sched_id=int(fields[1]), final_budget=int(fields[2]),
                           divide_exits=int(fields[3]), return_exits=int(fields[4]))
        else:
            raise RuntimeError(f"unknown host output: {line}")
    require(len(parks) == summary["parks"], "missing logical park")
    return parks, summary


def bits(x):
    return struct.pack(">d", x).hex()


def gates(rows):
    oracle_trace, oracle = rows["oracle"]
    off_trace, off = rows["off"]
    def without_native_provenance(row):
        return row[:4] + row[5:29] + row[30:]

    require(list(map(without_native_provenance, off_trace)) ==
            list(map(without_native_provenance, oracle_trace)),
            "interpreter and baseline JIT disagree at a real park")
    require(all(row[4] == row[29] == "1" for row in off_trace) and
            all(row[4] == row[29] == "0" for row in oracle_trace),
            "missing terminal-strip or interpreter provenance")
    want_steps = {200 + 199 * k: k for k in range(502)}
    partial = 0.0
    for i in range(1, 100001):
        frac = 1.0 / (i * i)
        partial += frac
        if i in want_steps:
            k = want_steps[i]
            row = off_trace[k]
            require(row[:4] == ["9", "4294965532", "0", str(k + 1)] and
                    row[20:25] == [bits(1), bits(100001), bits(0), bits(partial), bits(i + 1)] and
                    row[26:29] == [bits(i * i), bits(1), bits(frac)],
                    f"wrong cadence, latch, scheduler ID or arithmetic at quantum {k + 1}")
    for label, (trace, census) in rows.items():
        require(census["result"] == bits(partial) and census["return_exits"] == (label != "oracle") and
                not census["divide_exits"], f"{label}: wrong output or native path")
        require(census["switch_in"] == census["switch_out"] == census["physical_parks"] + 1 and
                census["parks"] == census["physical_parks"] + census["carry_parks"] + census["trampoline_parks"] and
                census["epoch_proofs"] == census["carry_parks"], f"{label}: inconsistent physical counts")
        require(census["vm_entries"] + census["carry_parks"] == census["parks"] + 1,
                f"{label}: VM entry was not preserved or reduced exactly")
        if label == "oracle":
            require(census["trampoline_entries"] == census["actual_validations"] == 0 and
                    "unit" not in census, "oracle entered native")
            continue
        unit = census["unit"]
        external_retry = int(label.startswith("interrupt-retry"))
        require(unit["entries"] == census["trampoline_entries"] == census["vm_entries"] and
                census["actual_validations"] == unit["entries"] + census["carry_parks"] + census["failed_validation"] and
                unit["entries"] > 0 and unit["retries"] == census["parks"] and
                unit["edges"] == 100000 + census["parks"] and
                unit["retired"][:9] == [1, 1, 100001, 100001, 100000, 100000, 100000, 100000, 100000] and
                unit["retired"][9:] == [100000 - census["parks"] + external_retry, 0],
                f"{label}: wrong physical entry, original retry or retirement counts")
        if label == "off" or label.endswith("-off") or label == "fair":
            require(not census["carry_parks"] and not census["trampoline_parks"],
                    f"{label}: unexpectedly renewed")
        elif label == "trampoline":
            require(census["trampoline_parks"] > 0 and not census["carry_parks"], "zero trampoline renewals")
        else:
            require(census["carry_parks"] > 0 and not census["trampoline_parks"], f"{label}: zero carry renewals")
        if label in ("trampoline", "carry", "peer", "timer", "interrupt", "interrupt-due", "interrupt-retry", "mutation"):
            reference_trace, reference = rows.get(label + "-off", rows["off"])
            require(trace == reference_trace, f"{label}: logical park records differ")
            require({k: v for k, v in unit.items() if k != "entries"} ==
                    {k: v for k, v in reference["unit"].items() if k != "entries"},
                    f"{label}: native counters differ (apart from real entry counts)")
            for key in ("sched_id", "final_budget", "epochs", "wakes", "runs", "fair_rollovers"):
                require(census[key] == reference[key], f"{label}: {key} differs")
    require(off["parks"] == len(want_steps) == oracle["parks"] and off["final_budget"] == 98 and
            rows["carry"][1]["refused_fair"] and rows["trampoline"][1]["refused_fair"],
            "unexpected coverage of quanta/fairness")
    fair = rows["fair"][1]
    require(fair["refused_fair"] == off["parks"] and fair["parks"] == off["parks"] and
            fair["fair_rollovers"] == off["parks"] + 1 and off["fair_rollovers"] == 8,
            "fairness was bypassed")
    for mode in ("peer", "timer", "interrupt", "interrupt-due", "interrupt-retry"):
        trace, census = rows[mode]
        refusal = "interrupt" if mode.startswith("interrupt") else mode
        require(census[f"refused_{refusal}"] == census["injected"] == 1 and
                census["acked" if refusal == "interrupt" else "peer_seen"] == 1,
                f"{mode}: no actual refusal and ordinary event progress")
        if refusal == "interrupt":
            row = trace[4 if mode == "interrupt-retry" else 3]
            expected = {"interrupt": ["1", "1", "2"], "interrupt-due": ["1", "0", "1"],
                        "interrupt-retry": ["200", "200", "2"]}[mode]
            require([row[29], row[2], row[4]] == expected and census["collected"] == 1,
                    f"{mode}: wrong credit/provenance, or missed ordinary host GC")
    mutation = rows["mutation"][1]
    mutation_off = rows["mutation-off"][1]
    require(mutation["failed_validation"] == mutation["injected"] == mutation["restored_word"] ==
            mutation_off["injected"] == mutation_off["restored_word"] == 1 and
            not mutation_off["failed_validation"] and
            mutation["carry_parks"] == rows["carry"][1]["carry_parks"] - 1,
            "raw bytecode edit did not refuse the attempted renewal cleanly")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, help="fresh private scratch directory (default: under build/)")
    args = parser.parse_args()
    require(platform.system() == "Darwin" and platform.machine() == "arm64", "requires macOS/arm64")
    out = args.out.resolve() if args.out else Path(tempfile.mkdtemp(prefix="quiet-jit-", dir=BUILD))
    if args.out:
        out.mkdir(mode=0o700)
    print(f"scratch: {out}", flush=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_", "DYLD_", "LD_"))}
    env.update(BENDER_LANES="0", BENDER_TIMESLICE="1", BENDER_NO_PROFILE="1", BENDER_NATIVE_EXECUTORS="1",
               BENDER_NATIVE_SCALAR_STRIPS="1", BENDER_NATIVE_S4="0", BENDER_SCHED_FAIRTICK="61")
    commands = []

    def command(*args, overrides=None):
        cmd = list(map(str, args))
        commands.append(cmd)
        p = subprocess.run(cmd, env=env | (overrides or {}), cwd=REPO, capture_output=True, timeout=90)
        if p.returncode:
            raise RuntimeError(f"{cmd}: exit {p.returncode}\n{p.stderr.decode(errors='replace')}")
        return p.stdout

    fixture = HERE.parent / "reduction-replay/reciprocal.ben"
    raw = BUILD / "c/bender.c"
    base = replay_base(env)
    replay = REPLAY["Replay"](out, BUILD)
    source = replay.command(replay.host, "emit", fixture)
    (out / "emitted.c").write_bytes(source)
    unit = executor(source)
    (out / "unit.c").write_bytes(unit)
    include = out / "include"
    shutil.copytree(replay.include, include, ignore=shutil.ignore_patterns("*.ben"))
    shutil.copyfile(HERE / "probe.h", include / "probe.h")
    dso = REPLAY["compile_unit"](unit, out, include)
    require(command("/usr/bin/nm", "-gUj", dso).split() ==
            [b"_desktop_jit_unit", b"_quiet_unit_stats"], "unexpected DSO exports")
    (out / "unit.arm64.txt").write_bytes(command("/usr/bin/otool", "-tvV", dso))
    scratch_runtime = out / "runtime.c"
    scratch_runtime.write_text(runtime(raw.read_text(), base=base))
    host = out / "quiet-host"
    flags = ("-std=c99", "-O2", "-fno-fast-math", "-ffp-contract=off", "-fwrapv", "-fno-math-errno",
             "-fno-trapping-math", "-fvisibility=hidden", "-fPIC", "-DBENDER_NATIVE_EXECUTORS",
             "-UNDEBUG", "-I", include, "-I", REPO / "src/core", "-I", HERE)
    command(CLANG, *flags, scratch_runtime, HERE / "host.c", "-Wl,-export_dynamic", "-lm", "-lpthread", "-o", host)

    runs = {
        "oracle": (0, 0, None), "off": (0, 0, dso), "trampoline": (1, 0, dso), "carry": (2, 0, dso),
        "fair": (2, 0, dso),
    }
    for i, label in enumerate(("peer", "timer", "interrupt", "interrupt-due", "interrupt-retry", "mutation"), start=1):
        runs[label + "-off"] = (0, i, dso)
        runs[label] = (2, i, dso)
    rows = {}
    traces = {}
    for label, (mode, test, image) in runs.items():
        cmd = [host, mode, test] + ([image] if image else [])
        trace = command(*cmd, overrides={"BENDER_SCHED_FAIRTICK": "1"} if label == "fair" else None)
        (out / f"{label}.txt").write_bytes(trace)
        traces[label] = sha(trace)
        rows[label] = parse(trace)
    gates(rows)
    receipt = {
        "authorship": "AI-authored closed JIT continuation differential under user direction",
        "base": base,
        "revision": command("git", "rev-parse", "HEAD").decode().strip(),
        "compiler": command(CLANG, "--version").decode().strip(),
        "platform": platform.platform(),
        "env": {k: v for k, v in env.items() if k.startswith("BENDER_")},
        "proof_input_sha256": {name: sha(HERE / name) for name in ("run.py", "runtime.inc", "probe.h", "host.c")},
        "sha256": {path.name: sha(path) for path in (raw, scratch_runtime, out / "emitted.c", out / "unit.c", host, dso)},
        "raw_trace_sha256": traces,
        "logical_trace_sha256": {k: sha(json.dumps(v[0], separators=(",", ":")).encode()) for k, v in rows.items()},
        "runs": {k: v[1] for k, v in rows.items()},
    }
    (out / "commands.json").write_text(json.dumps(commands, indent=2) + "\n")
    (out / "receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")
    print(out / "receipt.json")


if __name__ == "__main__":
    main()

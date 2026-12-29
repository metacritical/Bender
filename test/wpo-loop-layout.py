"""AI-authored production AOT differential.

Run `python3 -B test/wpo-loop-layout.py` with a native-executors build and a
C compiler on a POSIX host. WPO_MACHINE_BUILD may override the build directory;
CC and WPO_LOOP_ARRAY_CLIBS override the compiler and probe link libraries.
"""

import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("WPO_MACHINE_BUILD", ROOT / "build")).resolve()
SOURCE = ROOT / "test/fixtures/wpo-loop-layout.ben"
NAME = "wpo-loop-layout-pair"

PROBE = r"""
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <stdio.h>
#include "native.c"

static BenderFiber *spawn(BenderFunction *fn, double x, double early, double middle) {
    Bender args[] = {bender_wrap_integer(5), bender_wrap_number(x), bender_wrap_number(early),
                     bender_wrap_number(middle), bender_wrap_integer(2)};
    BenderFiber *f = bender_fiber(fn, 1024, 5, args);
    bender_gcroot(bender_wrap_fiber(f));
    return f;
}

static uint64_t allocations(void) {
    return bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS);
}

static void pressure(BenderFunction *fn) {
    BenderFiber *f = spawn(fn, 10, 1, 2);
    BenderFuncDef *d = fn->def;
    uint32_t *pc = d->bytecode, *saved = bender_fiber_frame(f)->pc;
    const size_t pages = sizeof(f->young_top) / sizeof(f->young_top[0]);
    const size_t margin = (pages + 1) * BENDER_NA_PAGE_SIZE;
    const size_t major = bender_vm.gc_interval + bender_vm.gc_major_live_blocks * BENDER_FULL_SCALE;
    assert(major > margin);
    const size_t old = bender_vm.next_collection;
    bender_vm.next_collection = major - margin - 1; /* one-birth budget would pass */
    bender_vm.fiber = f;
    NfCtx ctx;
    assert(bender_native_frame_enter(&ctx, f, BENDER_NATIVE_FRAME_LOCAL_GC_VERSION, sizeof(ctx)));
    assert(nx_loop_array_gc_room(&ctx, 1));
    uint64_t count = allocations();
    assert(CODE.execute(f, d, &pc) == BENDER_NATIVE_VM);
    assert(pc == d->bytecode && saved == bender_fiber_frame(f)->pc);
    assert(allocations() == count);
    bender_vm.next_collection = old;
    bender_vm.fiber = NULL;
    bender_gcunroot(bender_wrap_fiber(f));
}

static void overflow(BenderFunction *fn, int born, double x, double early, double middle) {
    BenderFiber *f = spawn(fn, x, early, middle);
    BenderFuncDef *d = fn->def;
    uint32_t *pc = d->bytecode;
    uint32_t *commit = bender_fiber_frame(f)->pc, *op = NULL;
    /* The fixture's three multiplies run before, between and after the births. */
    int muls = 0;
    for (uint32_t *word = d->bytecode; word < d->bytecode + d->bytecode_length; ++word) {
        unsigned opcode = *word & 255u;
        if (opcode == JOP_GET || opcode == JOP_GET_INDEX) commit = word;
        if (opcode == JOP_MULTIPLY && muls++ == born) {
            op = word;
            break;
        }
    }
    assert(op);
    bender_vm.fiber = f;
    uint64_t count = allocations();
    assert(CODE.execute(f, d, &pc) == BENDER_NATIVE_VM);
    assert(pc == op + 1 && bender_fiber_frame(f)->pc == commit);
    assert(f->stacktop == f->stackstart);
    if (allocations() != count + (uint64_t) born) {
        fprintf(stderr, "overflow after %d births materialized %llu allocations\n",
                born, (unsigned long long) (allocations() - count));
        assert(0);
    }
    Bender *s = f->data + f->frame;
    assert(bender_unwrap_number(s[(*op >> 8) & 255u]) == INFINITY);
    int aliases[5] = {0};
    BenderArray *objects[5] = {0};
    for (int i = 0; i < d->slotcount; ++i) {
        if (!bender_checktype(s[i], BENDER_ARRAY)) continue;
        BenderArray *a = bender_unwrap_array(s[i]);
        assert(a->count == 1 || a->count == 4);
        assert(!objects[a->count] || objects[a->count] == a);
        objects[a->count] = a;
        ++aliases[a->count];
    }
    assert(aliases[1] == (born >= 1 ? 2 : 0) && aliases[4] == (born == 2 ? 2 : 0));
    if (born >= 1) assert(bender_unwrap_number(objects[1]->data[0]) == x);
    if (born == 2) {
        assert(bender_unwrap_number(objects[4]->data[0]) == x);
        assert(bender_unwrap_number(objects[4]->data[1]) == 5);
        assert(bender_unwrap_number(objects[4]->data[3]) == 4);
    }
    bender_vm.fiber = NULL;
    bender_gcunroot(bender_wrap_fiber(f));
}

#ifndef BENDER_NO_INTERPRETER_INTERRUPT
static void same_frame(BenderFiber *vm, BenderFiber *native) {
    BenderStackFrame *vf = bender_fiber_frame(vm), *nf = bender_fiber_frame(native);
    Bender *v = vm->data + vm->frame, *n = native->data + native->frame;
    assert(vf->pc == nf->pc && (*vf->pc & 255u) == JOP_JUMP && vm->flags == native->flags);
    assert(vm->stacktop == native->stacktop && vm->stackstart == native->stackstart);
    int aliases = 0;
    for (int i = 0; i < vf->func->def->slotcount; ++i) {
        if (!bender_checktype(v[i], BENDER_ARRAY)) {
            assert(bender_equals(v[i], n[i]));
            continue;
        }
        ++aliases;
        assert(bender_checktype(n[i], BENDER_ARRAY));
        BenderArray *a = bender_unwrap_array(v[i]), *b = bender_unwrap_array(n[i]);
        assert(a != b && a->count == b->count);
        for (int j = 0; j < a->count; ++j) assert(bender_equals(a->data[j], b->data[j]));
        for (int j = 0; j < i; ++j)
            if (bender_checktype(v[j], BENDER_ARRAY))
                assert((a == bender_unwrap_array(v[j])) == (b == bender_unwrap_array(n[j])));
    }
    assert(aliases == 4);
}

static void interrupt(BenderFunction *fn) {
    BenderFiber *vm = spawn(fn, 10, 1, 2), *native = spawn(fn, 10, 1, 2);
    Bender a, b;
    bender_vm.quantum = 1;
    bender_vm.quantum_inherit = 2;
    assert(bender_continue(vm, bender_wrap_nil(), &a) == BENDER_SIGNAL_INTERRUPT);
    assert(bender_native_register(fn, &CODE));
    bender_vm.quantum_inherit = 2;
    uint64_t count = allocations();
    assert(bender_continue(native, bender_wrap_nil(), &b) == BENDER_SIGNAL_INTERRUPT);
    assert(allocations() == count + 2 && EDGES == 2);
    assert(bender_vm.quantum_remaining == 0 && bender_equals(a, b));
    same_frame(vm, native);
    bender_collect();
    same_frame(vm, native);
    bender_vm.quantum = 0;
    assert(bender_continue(vm, bender_wrap_integer(999), &a) == BENDER_SIGNAL_OK);
    assert(bender_continue(native, bender_wrap_integer(999), &b) == BENDER_SIGNAL_OK);
    assert(bender_equals(a, b) && bender_unwrap_number(b) == 120);
    bender_gcunroot(bender_wrap_fiber(vm));
    bender_gcunroot(bender_wrap_fiber(native));
}
#endif

int main(void) {
    bender_native_work_counters(1);
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender fixture, fn;
    assert(!bender_dostring(env, "(dofile \"test/fixtures/wpo-loop-layout.ben\" :env (make-env))",
                            "wpo-loop-layout", &fixture));
    assert(bender_checktype(fixture, BENDER_TABLE));
    bender_gcroot(fixture);
    assert(bender_resolve(bender_unwrap_table(fixture), bender_csymbol("wpo-loop-layout-pair"),
                          &fn) == BENDER_BINDING_DEF);
    assert(bender_checktype(fn, BENDER_FUNCTION));
    BenderFunction *f = bender_unwrap_function(fn);
    assert(bender_native_matches(f->def, &CODE));
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
    interrupt(f); /* run the VM oracle before registering its native descriptor */
#else
    assert(bender_native_register(f, &CODE));
#endif
    pressure(f);
    bender_vm.native_continuation = 0;
    overflow(f, 0, 1e308, 2, 2);
    overflow(f, 1, 10, 1, 1e308);
    overflow(f, 2, 1e308, 1, 2);
    assert(!bender_vm.native_calls_ok);
    bender_deinit();
    return 0;
}
"""


def check(work):
    tree = work / "tree"
    tree.mkdir()
    for name, path in (("tools", ROOT / "tools"), ("src", ROOT / "src"), ("build", BUILD)):
        (tree / name).symlink_to(path, target_is_directory=True)
    env = {key: value for key, value in os.environ.items() if not key.startswith("BENDER_")}
    env.update(LC_ALL="C", BENDER_TOOLS=str(tree / "tools"), BENDER_NATIVE_EXECUTORS="1",
               BENDER_NO_PROFILE="1", BENDER_JIT="off", BENDER_QUANTUM_REFILL="0",
               BENDER_SCHED_FAIRTICK="0", BENDER_WPO_PGO="0", BENDER_WPO_SCALAR="0",
               XDG_CACHE_HOME=str(work / "cache"))

    def run(*argv, **settings):
        result = subprocess.run(argv, cwd=ROOT, stdin=subprocess.DEVNULL, capture_output=True,
                                timeout=180, env={**env, **settings})
        if result.returncode:
            raise RuntimeError((argv, result.stdout.decode(), result.stderr.decode()))
        return result

    images = {}
    for enabled in ("0", "1"):
        images[enabled] = image = work / f"image-{enabled}"
        build = run(BUILD / "bender", "build", SOURCE, "--production", "--no-pgo",
                    "--no-incremental", "--no-jit", "-o", image,
                    BENDER_WPO_LOOP_ARRAY=enabled, BENDER_WPO_SITES="1")
        selected = re.findall(rb"^native-executor (\d+) " + NAME.encode() + rb" loop-array$",
                              build.stdout, re.M)
        assert len(selected) == int(enabled), build.stdout
        if selected:
            ident = int(selected[0])
            generated = image.with_name(image.name + "-native")
    source = work / "probe.c"
    source.write_text(PROBE)
    compiler = shlex.split(os.environ.get("CC", "cc"))
    libs = shlex.split(os.environ.get("WPO_LOOP_ARRAY_CLIBS", "-lm -ldl -lpthread"))
    probe = work / "probe"
    run(*compiler, "-std=c99", "-O2", "-ffp-contract=off", "-fno-fast-math", "-UNDEBUG",
        "-I", BUILD, "-I", ROOT / "src/include", "-I", ROOT / "src/conf",
        "-iquote", ROOT / "src/core", "-I", generated, "-DBENDER_NATIVE_TELEMETRY=1",
        f"-DCODE=nx_{ident}_code", f"-DEDGES=nx_{ident}_edges",
        source, BUILD / "libbender.a", *libs, "-o", probe)
    run(probe, BENDER_GC_VERIFY="1", BENDER_HEAP_VERIFY="1")

    for workload in ("fast", "recover"):
        vm = run(BUILD / "bender", "--no-jit", SOURCE, workload, BENDER_NATIVE_EXECUTORS="0")
        profiles = {}
        for lane, enabled, settings in (
            ("off", "0", {}),
            ("on", "1", {}),
            ("forced", "1", {"BENDER_NATIVE_FORCE_DEOPT": "1"}),
            ("verified", "1", {"BENDER_GC_VERIFY": "1", "BENDER_HEAP_VERIFY": "1",
                               "BENDER_NATIVE_NO_CONTINUATION": "1"}),
        ):
            report = work / f"{lane}-{workload}.json"
            actual = run(images[enabled], "--work-profile", report, workload, **settings)
            assert actual.stdout == vm.stdout, (workload, lane, actual.stdout, vm.stdout)
            stderr = re.sub(rb"^(native_init: available \d+ frame executors|work-profile: .+)\n",
                            b"", actual.stderr, flags=re.M)
            assert stderr == vm.stderr, (workload, lane, stderr, vm.stderr)
            profiles[lane] = json.loads(report.read_text())
        if workload == "fast":
            def ops(lane):
                return {r["name"]: r["ops"] for r in profiles[lane]["top_native_ops"]}.get(NAME, 0)

            def allocated(lane):
                return profiles[lane]["advisory_gc"]["allocations"]

            assert ops("on") == ops("verified") > ops("forced")
            assert allocated("off") == allocated("forced")
            assert allocated("off") - allocated("on") == 2 * (64 + 2)
        else:
            assert profiles["verified"]["advisory_gc"]["major_cycles"] > 0
    print("loop layout: production selection, 132 elided births, exact recovery frames and GC passed")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="loop-layout-", dir=ROOT.parent) as folder:
        check(Path(folder))

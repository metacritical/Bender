/* AI-authored untimed differential: whole real fibers, not synthetic slots
 * passed to a descriptor. Compare the ordered poll/gate traces word for word. */
#include "state.h"
#include "fiber.h"
#include "fib-executor.h"
#include "frame-probe.h"
#include <assert.h>
#include <fenv.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(FIB_GEN_DESC)
/* A generated executor's descriptor is static in the image's native.c: the
 * proof takes whatever the image attached to fib's definition. */
static const BenderNativeCode *fib_gen_code;
#define fib_frame_code (*fib_gen_code)
#elif defined(FIB_FRAME_INTEGRATED)
#include "native_fib_frame.h"
#define fib_frame_code bender_native_fib_frame_code
#else
extern const BenderNativeCode fib_frame_code;
#endif
/* Candidate B's production path (exits mode) has no per-call hooks: its
 * callee frames are virtual between exits. There the hook trace is not
 * compared, hook statistics come from the VM arm, and every exit still
 * compares whole fibers (same_frames). Audit modes compare every hook. */
#if defined(FIB_FRAME_EXIT_SLOTS_ONLY) && !defined(BENDER_NATIVE_FIB_FRAME_A) && \
    !defined(BENDER_NATIVE_FIB_FRAME_LEGACY)
#define FIB_REC_EXITS 1
#endif
FibFrameCounts ff_counts;
#ifdef FIB_GEN_DESC
/* NRG_PROOF_COUNTS hook of <bender-native-rec.h>, fed into the same counts. */
#include <bender-native-rec.h>
void nrg_proof_count(int event, int site) {
    switch (event) {
    case NRG_EV_ENTRY: ++ff_counts.entries; break;
    case NRG_EV_PUSH: ++ff_counts.push[site]; break;
    case NRG_EV_POP: ++ff_counts.pop[site]; break;
    case NRG_EV_PARK: ++ff_counts.park[site]; break;
    case NRG_EV_GROWTH: ++ff_counts.growth_exits; break;
    }
}
#endif
static BenderFunction *fib;
static BenderFiber *observed;
static int replay, trace_on, force_gate, forced, gc_pending;
static size_t used, pos, capacity, gc_before, compared_words;
static uint64_t *words;
static unsigned differential_cases, compared_resumes, compared_parks;

typedef struct {
    unsigned poll[2], park[2], push[2], pop[2], growth, max_depth;
    unsigned forced_gc[2], cap[2], native_pop[2];
    int last_capacity;
} Stats;
static Stats stats;

static void emit(uint64_t x) {
    if (!trace_on) return;
#ifdef FIB_REC_EXITS
    (void)x;
    return;
#endif
    if (replay) {
        if (pos >= used || words[pos] != x) {
            fprintf(stderr, "case %u resume %u word %zu/%zu: %016" PRIx64 " vs %016" PRIx64 "\n",
                    differential_cases, compared_resumes, pos, used, pos < used ? words[pos] : 0, x);
            abort();
        }
        ++pos;
        return;
    }
    if (used == capacity) {
        capacity = capacity ? capacity * 2 : 4096;
        words = realloc(words, capacity * sizeof *words);
        assert(words);
    }
    words[used++] = x;
}

static void snapshot(BenderFiber *f, const uint32_t *current) {
    emit(f->flags); emit((unsigned)f->frame); emit((unsigned)f->capacity);
    emit((unsigned)f->stackstart); emit((unsigned)f->stacktop); emit(f->stack_overflowed);
    emit((unsigned)bender_vm.quantum_remaining);
    for (int j = f->stackstart; j < f->stacktop; ++j) emit(bender_u64(f->data[j]));
    unsigned depth = 0;
    for (int i = f->frame; i; ++depth) {
        BenderStackFrame *fr = bender_stack_frame(f->data + i);
        assert(fr->func == fib && !fr->env);
        /* At a poll the current PC is a VM register. The saved, relevant PC
         * is compared for every inactive frame, and for all frames at gates. */
        emit((uintptr_t)(depth || !current ? fr->pc : current));
        emit((unsigned)fr->flags); emit((unsigned)fr->prevframe);
        for (int j = 0; j < 6; ++j) {
#ifdef FIB_FRAME_EXIT_SLOTS_ONLY
            /* Lazily filled slots 1..5 may be stale between exits;
             * same_frames() still compares all six slots at every exit. */
            if (j >= 1) { emit(0); continue; }
#endif
            emit(bender_u64(f->data[i + j]));
        }
        i = fr->prevframe;
    }
    emit(depth);
    if (depth > stats.max_depth) stats.max_depth = depth;
}

static int site_of(const uint32_t *pc) {
    if (pc == fib->def->bytecode + 5) return 0;
    if (pc == fib->def->bytecode + 7) return 1;
    return -1;
}

void ff_poll(BenderFiber *f, uint32_t *pc, int native) {
    (void)native;
    if (f != observed || !observed || !pc || bender_fiber_frame(f)->func != fib) return;
    int site = site_of(pc);
    if (site < 0) return;
    ++stats.poll[site];
    int suspend = bender_atomic_load_relaxed(&bender_vm.auto_suspend);
    if (suspend || (bender_vm.quantum && bender_vm.quantum_remaining <= 1)) ++stats.park[site];
    emit(1); emit((unsigned)site); emit((unsigned)suspend);
    snapshot(f, pc);
}

void ff_gate(BenderFiber *f, int kind, int native, int phase) {
    if (f != observed || !observed || bender_fiber_frame(f)->func != fib) return;
    BenderStackFrame *fr = bender_fiber_frame(f);
    if (kind == 1) {
        if (!fr->prevframe) return;
        fr = bender_stack_frame(f->data + fr->prevframe);
    }
    int site = fr->func == fib ? site_of(fr->pc) : -1;
    if (site < 0) return;
    if (!phase) {
        if (kind == 1) {
            ++stats.push[site];
            if (f->capacity != stats.last_capacity) ++stats.growth;
            stats.last_capacity = f->capacity;
        } else {
            ++stats.pop[site];
            if (native) ++stats.native_pop[site];
        }
        emit((unsigned)kind + 1); emit((unsigned)site);
        snapshot(f, NULL);
        if (kind == force_gate && !forced) {
            assert(!replay || native); /* actually force the private slow seam */
            gc_before = bender_vm.gc_interval + bender_vm.gc_major_live_blocks * 1024;
            assert(gc_before > 0);
            bender_vm.next_collection = gc_before;
            gc_pending = 1;
            forced = 1;
        }
    } else if (gc_pending) {
        assert(bender_vm.next_collection < gc_before);
        gc_pending = 0;
        ++stats.forced_gc[kind - 1];
        emit(4); emit((unsigned)site);
        snapshot(f, NULL);
    }
}

void ff_cap(BenderFiber *f, uint32_t *pc, int kind) {
    if (f != observed || !observed) return;
    ++stats.cap[kind - 1];
    if (kind == 1) {
        assert(pc == fib->def->bytecode && bender_fiber_frame(f)->pc == pc);
    } else {
        assert(site_of(pc - 1) >= 0 && bender_fiber_frame(f)->pc == pc - 1);
    }
}

static void start(BenderFiber *f, int compare, int force) {
    observed = f;
    replay = compare;
    force_gate = force;
    forced = gc_pending = 0;
    stats = (Stats){.last_capacity = f->capacity};
    ff_counts = (FibFrameCounts){0};
    memset(&fib_probe, 0, sizeof fib_probe);
}

static void counts(const char *tag, const char *arm) {
    int old = !strcmp(arm, "old");
    printf("{\"test\":\"%s\",\"arm\":\"%s\",\"entries\":%u,"
           "\"push\":[%u,%u],\"pop\":[%u,%u],\"poll\":[%u,%u],\"park\":[%u,%u],"
           "\"native_push\":[%u,%u],\"native_pop\":[%u,%u],\"native_park\":[%u,%u],"
           "\"cap\":[%u,%u],\"growth\":%u,\"native_growth_exits\":%u,\"max_trace_depth\":%u}\n",
           tag, arm, old ? fib_probe.entered : ff_counts.entries,
           stats.push[0], stats.push[1], stats.pop[0], stats.pop[1],
           stats.poll[0], stats.poll[1], stats.park[0], stats.park[1],
           old ? fib_probe.entered_call[0] : ff_counts.push[0],
           old ? fib_probe.entered_call[1] : ff_counts.push[1], stats.native_pop[0], stats.native_pop[1],
           old ? fib_probe.parked_call[0] : ff_counts.park[0],
           old ? fib_probe.parked_call[1] : ff_counts.park[1],
           stats.cap[0], stats.cap[1], stats.growth, ff_counts.growth_exits, stats.max_depth);
}

void fib_frame_attest_begin(BenderFiber *f, BenderFunction *fn) {
    fib = fn;
    start(f, 0, 0);
}

void fib_frame_attest_end(const char *arm) {
    assert(stats.push[0] == 10945 && stats.push[1] == 10945);
    assert(stats.pop[0] == 10945 && stats.pop[1] == 10945);
    assert(stats.park[0] == 58 && stats.park[1] == 51);
    assert(stats.poll[0] == 11003 && stats.poll[1] == 10996);
    counts("timed-caller", arm);
    observed = NULL;
}

typedef struct {
    BenderFiber *vm, *frame;
    Bender result;
    unsigned parks[2], depth;
    Stats sum;
    FibFrameCounts native;
} Pair;

static BenderFiber *spawn(BenderFunction *fn, int capacity_, Bender arg) {
    BenderFiber *f = bender_fiber(fn, capacity_, 1, &arg);
    assert(f);
    bender_gcroot(bender_wrap_fiber(f));
    return f;
}

static Pair pair(Bender arg, int slots) {
    return (Pair){.vm = spawn(fib, slots, arg), .frame = spawn(fib, slots, arg)};
}

static void release(Pair *p) {
    bender_gcunroot(bender_wrap_fiber(p->vm));
    bender_gcunroot(bender_wrap_fiber(p->frame));
}

static int same(Bender x, Bender y) {
    return bender_u64(x) == bender_u64(y) ||
           (bender_checktype(x, BENDER_STRING) && bender_checktype(y, BENDER_STRING) && bender_equals(x, y));
}

static unsigned same_frames(BenderFiber *a, BenderFiber *b) {
    assert(a->flags == b->flags && a->stack_overflowed == b->stack_overflowed &&
           a->frame == b->frame && a->capacity == b->capacity);
    assert(a->stackstart == b->stackstart && a->stacktop == b->stacktop);
    for (int j = a->stackstart; j < a->stacktop; ++j) assert(same(a->data[j], b->data[j]));
    unsigned depth = 0;
    for (int i = a->frame; i; ++depth) {
        BenderStackFrame *x = bender_stack_frame(a->data + i), *y = bender_stack_frame(b->data + i);
        assert(x->func == fib && y->func == fib && !x->env && !y->env);
        assert(x->pc == y->pc && x->flags == y->flags && x->prevframe == y->prevframe);
        for (int j = 0; j < 6; ++j) assert(same(a->data[i + j], b->data[i + j]));
        i = x->prevframe;
    }
    return depth;
}

static BenderSignal resume(Pair *p, int q, int suspend, int force, int exceptions) {
    BenderSignal signal[2];
    int left[2], flags[2];
    Stats vm_stats = {0};
    Bender out[2];
    used = pos = 0;
    trace_on = 1;
    for (int i = 0; i < 2; ++i) {
        BenderFiber *f = i ? p->frame : p->vm;
        /* In the integrated proof the generated image has already attached
         * the real descriptor; leave it attached in both differential arms. */
#ifdef FIB_FRAME_INTEGRATED
        assert(fib->def->native_code == &fib_frame_code);
        bender_vm.native_possible = i;
#else
        fib->def->native_code = i ? &fib_frame_code : NULL;
#endif
        start(f, i, force);
        bender_vm.quantum = q != 0;
        bender_vm.quantum_inherit = q;
        Bender input = bender_fiber_status(f) == BENDER_STATUS_NEW
            ? bender_wrap_nil() : bender_wrap_number(9876.5);
        assert(!feclearexcept(FE_ALL_EXCEPT));
        if (exceptions) assert(!feraiseexcept(exceptions));
        if (suspend) bender_interpreter_interrupt(NULL);
        signal[i] = bender_continue(f, input, &out[i]);
        flags[i] = fetestexcept(FE_ALL_EXCEPT);
        left[i] = bender_vm.quantum_remaining;
        if (suspend) bender_interpreter_interrupt_handled(NULL);
        if (!i) bender_gcroot(out[0]);
#ifdef FIB_REC_EXITS
        /* The forced gate is a hook-time mutation; only the VM arm has it. */
        if (force && !i) assert(stats.forced_gc[force - 1] == 1);
        if (!i) vm_stats = stats;
    }
    stats = vm_stats;
#else
        if (force) assert(stats.forced_gc[force - 1] == 1);
        (void)vm_stats;
    }
#endif
    assert(pos == used && signal[0] == signal[1] && same(out[0], out[1]));
    if (left[0] != left[1] || flags[0] != flags[1])
        fprintf(stderr, "case %u resume %u: quantum left %d vs %d, fp flags %#x vs %#x, q=%d signal %d\n",
                differential_cases, compared_resumes, left[0], left[1], flags[0], flags[1], q, signal[1]);
    assert(left[0] == left[1] && flags[0] == flags[1]);
    unsigned depth = same_frames(p->vm, p->frame);
    if (signal[1] == BENDER_SIGNAL_INTERRUPT) {
        int site = site_of(bender_fiber_frame(p->frame)->pc);
        assert(site >= 0);
        ++p->parks[site];
        ++compared_parks;
        if (depth > p->depth) p->depth = depth;
    }
    for (int site = 0; site < 2; ++site) {
        p->sum.poll[site] += stats.poll[site];
        p->sum.push[site] += stats.push[site];
        p->sum.pop[site] += stats.pop[site];
        p->sum.cap[site] += stats.cap[site];
        p->native.push[site] += ff_counts.push[site];
        p->native.pop[site] += ff_counts.pop[site];
        p->native.park[site] += ff_counts.park[site];
    }
    p->sum.growth += stats.growth;
    p->native.entries += ff_counts.entries;
    p->native.growth_exits += ff_counts.growth_exits;
    p->result = out[1];
    bender_gcunroot(out[0]);
    observed = NULL;
    trace_on = 0;
    compared_words += used;
    ++compared_resumes;
    return signal[1];
}

static void finish(Pair *p, int q) {
    BenderSignal sig;
    unsigned parks = 0;
    while ((sig = resume(p, q, 0, 0, 0)) == BENDER_SIGNAL_INTERRUPT) assert(++parks < 20000);
    assert(sig == BENDER_SIGNAL_OK);
}

static void vector(const char *path) {
    FILE *f = fopen(path, "wb");
    assert(f);
    int expected = 0, next = 1;
    for (int n = 0; n <= 20; ++n) {
        Pair p = pair(bender_wrap_number(n), 64);
        finish(&p, BENDER_QUANTUM_BUDGET);
        assert(same(p.result, bender_wrap_number(expected)));
        uint64_t bits = bender_u64(p.result);
        for (int j = 0; j < 8; ++j) assert(fputc((int)((bits >> (8 * j)) & 255), f) != EOF);
        int sum = expected + next;
        expected = next;
        next = sum;
        if (n == 20) {
            assert(p.parks[0] == 58 && p.parks[1] == 51 && p.depth == 18);
            assert(p.sum.poll[0] == 11003 && p.sum.poll[1] == 10996);
            assert(p.sum.push[0] == 10945 && p.sum.push[1] == 10945);
            assert(p.sum.pop[0] == 10945 && p.sum.pop[1] == 10945);
            assert(p.native.push[0] && p.native.push[1] && p.native.pop[0] && p.native.pop[1]);
            assert(p.sum.growth == 2 && p.native.growth_exits == 2);
#ifdef BENDER_NATIVE_FIB_FRAME_LEGACY
            assert(p.sum.cap[0] && p.sum.cap[1]);
#else
            assert(!p.sum.cap[0] && !p.sum.cap[1]); /* no transition cap */
#endif
            printf("{\"test\":\"fib20-trace\",\"frames\":21891,\"result\":6765,"
                   "\"retries\":[58,51],\"max_park_depth\":18,\"growth\":%u,"
                   "\"native_entries\":%u,\"native_pushes\":%u,\"native_pops\":%u,\"native_parks\":%u,"
                   "\"push_pop_caps\":[%u,%u]}\n",
                   p.sum.growth, p.native.entries, p.native.push[0] + p.native.push[1],
                   p.native.pop[0] + p.native.pop[1], p.native.park[0] + p.native.park[1],
                   p.sum.cap[0], p.sum.cap[1]);
        }
        release(&p);
    }
    assert(!fclose(f));
}

static void matrix(void) {
    /* Same numerical/FP, budget and resume axes as the Mandelbrot harness,
     * adapted to unary recursion and real VM state, not two C leaf bodies. */
    Bender args[39];
    for (int i = 0; i <= 20; ++i) args[i] = bender_wrap_number(i);
    const Bender rejected[] = {
        {.number = -0.0}, {.number = -4}, {.number = 1.75}, {.number = 4.5}, {.number = 21},
        {.u64 = UINT64_C(0x7ff0000000000000)}, {.u64 = UINT64_C(0xfff0000000000000)},
        {.u64 = UINT64_C(0x7ff8000000000000)}, {.u64 = UINT64_C(0x7ff0000000000001)},
        bender_wrap_nil(), bender_wrap_true(), bender_wrap_false(), bender_ckeywordv("not-a-number"),
        bender_cstringv("not-a-number"), bender_wrap_array(bender_array(0)), bender_wrap_tuple(bender_tuple_n(NULL, 0)),
        {.u64 = UINT64_C(1)}, {.u64 = UINT64_C(0x4000000000000001)}
    };
    memcpy(args + 21, rejected, sizeof rejected);
    for (int i = 21; i < 39; ++i) bender_gcroot(args[i]);
    const int modes[] = {FE_TONEAREST, FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO};
    const int budgets[] = {0, 1, 2, 3, 63, 64, 65, 200};
    for (unsigned m = 0; m < sizeof modes / sizeof *modes; ++m) {
        assert(!fesetround(modes[m]));
        for (int i = 0; i < 39; ++i)
            for (unsigned b = 0; b < sizeof budgets / sizeof *budgets; ++b) {
                Pair p = pair(args[i], 64);
                /* Stop invalid divergent recursions with a real VM limit. */
                if (i > 20) p.vm->maxstack = p.frame->maxstack = 54;
                resume(&p, budgets[b], 0, 0, b % 2 ? FE_DIVBYZERO : 0);
#ifdef FIB_GEN_DESC
                /* The generated executor admits any number (B admits only
                 * naturals); it must still refuse other rounding modes and
                 * non-number arguments. Every case compares whole fibers. */
                if (m || !bender_checktype(args[i], BENDER_NUMBER)) assert(p.native.entries == 0);
#else
                if (m || (i > 20 && i != 25)) assert(p.native.entries == 0);
#endif
                release(&p);
                ++differential_cases;
            }
    }
    assert(!fesetround(FE_TONEAREST));
    for (int i = 21; i < 39; ++i) bender_gcunroot(args[i]);
}

static void seed_pc(BenderFiber *f, int pc) {
    bender_fiber_frame(f)->pc = fib->def->bytecode + pc;
    Bender *s = f->data + f->frame;
    s[1] = bender_wrap_function(fib);
    s[2] = bender_wrap_false();
    s[3] = bender_wrap_number(pc <= 5 ? 3 : 2);
    s[4] = bender_wrap_number(2);
    s[5] = bender_wrap_number(1);
    f->flags |= BENDER_FIBER_RESUME_NO_SKIP | BENDER_FIBER_RESUME_NO_USEVAL;
}

static Bender hundred(int32_t argc, Bender *argv) {
    assert(argc == 1);
    (void)argv;
    return bender_wrap_number(100);
}

static Bender identity(int32_t argc, Bender *argv) {
    assert(argc == 1);
    return argv[0];
}

static void edges(void) {
    for (int pc = 1; pc <= 9; ++pc) {
        Pair p = pair(bender_wrap_number(4), 64);
        seed_pc(p.vm, pc);
        seed_pc(p.frame, pc);
        finish(&p, 2);
        release(&p);
        ++differential_cases;
    }
    Pair p = pair(bender_wrap_number(10), 64);
    assert(resume(&p, 2, 1, 0, FE_DIVBYZERO) == BENDER_SIGNAL_INTERRUPT);
    assert(p.native.park[0] == 1);
    assert(resume(&p, 1, 0, 0, 0) == BENDER_SIGNAL_INTERRUPT);
    assert(resume(&p, 1, 0, 0, 0) == BENDER_SIGNAL_INTERRUPT);
    bender_collect();
    same_frames(p.vm, p.frame);
    finish(&p, 2);
    assert(p.parks[0] == 90 && p.parks[1] == 88 && same(p.result, bender_wrap_number(55)));
    release(&p);
    ++differential_cases;

    for (int variant = 0; variant < 7; ++variant) {
        p = pair(bender_wrap_number(4), 64);
        if (variant == 0) {
            p.vm->maxstack = p.vm->stacktop;
            p.frame->maxstack = p.frame->stacktop;
            assert(resume(&p, 1, 0, 0, 0) == BENDER_SIGNAL_INTERRUPT);
            assert(resume(&p, 2, 0, 0, 0) == BENDER_SIGNAL_ERROR);
            assert(same(p.result, bender_cstringv("stack overflow")));
            assert(p.frame->stacktop == p.frame->stackstart + 1);
        } else if (variant == 1) {
            bender_fiber_push(p.vm, bender_wrap_number(42));
            bender_fiber_push(p.frame, bender_wrap_number(42));
            assert(resume(&p, 1, 0, 0, 0) == BENDER_SIGNAL_INTERRUPT);
            assert(resume(&p, 2, 0, 0, 0) == BENDER_SIGNAL_ERROR);
            assert(p.frame->stacktop == p.frame->stackstart + 2);
        } else if (variant == 2) {
            assert(resume(&p, 1, 0, 0, 0) == BENDER_SIGNAL_INTERRUPT);
            p.vm->data[p.vm->frame + 1] = p.frame->data[p.frame->frame + 1] = bender_wrap_cfunction(identity);
            finish(&p, 2);
            assert(same(p.result, bender_wrap_number(5)));
        } else if (variant == 6) {
            /* An ancestor suspended at its SECOND call with slot 4 replaced
             * by a non-number: `add 3 4 5` must raise the VM's own error, so
             * a native continuation must hand PC 8 back to the VM. */
            release(&p);
            p = pair(bender_wrap_number(6), 64);
            int32_t mid = 0;
            for (int tries = 0; !mid; ++tries) {
                assert(tries < 200);
                assert(resume(&p, 2, 0, 0, 0) == BENDER_SIGNAL_INTERRUPT);
                BenderFiber *g = p.frame;
                for (int32_t i = bender_fiber_frame(g)->prevframe; i; i = bender_stack_frame(g->data + i)->prevframe)
                    if (bender_stack_frame(g->data + i)->pc == fib->def->bytecode + 7 &&
                            bender_stack_frame(g->data + i)->prevframe) { mid = i; break; }
            }
            for (int i = 0; i < 2; ++i) {
                BenderFiber *g = i ? p.frame : p.vm;
                assert(bender_stack_frame(g->data + mid)->pc == fib->def->bytecode + 7);
                g->data[mid + 4] = bender_ckeywordv("not-a-number");
            }
            assert(resume(&p, 0, 0, 0, 0) == BENDER_SIGNAL_ERROR);
        } else if (variant == 5) {
            /* The same ancestor's callee slot replaced: its second call must
             * go to the replacement, so a native continuation must refuse. */
            assert(resume(&p, 3, 0, 0, 0) == BENDER_SIGNAL_INTERRUPT);
            for (int i = 0; i < 2; ++i) {
                BenderFiber *g = i ? p.frame : p.vm;
                int32_t mid = bender_fiber_frame(g)->prevframe;
                assert(mid && bender_stack_frame(g->data + mid)->pc == fib->def->bytecode + 5);
                g->data[mid + 1] = bender_wrap_cfunction(hundred);
            }
            finish(&p, 0); /* no parks: the chain itself returns into `mid` */
            assert(same(p.result, bender_wrap_number(102))); /* (1 + 100) + 1 */
        } else if (variant == 4) {
            /* A suspended, non-entrance ancestor with a tampered slot 5 (not
             * yet written by its second return). A native chain that later
             * continues it must leave that slot alone until the VM would. */
            assert(resume(&p, 3, 0, 0, 0) == BENDER_SIGNAL_INTERRUPT);
            for (int i = 0; i < 2; ++i) {
                BenderFiber *g = i ? p.frame : p.vm;
                int32_t mid = bender_fiber_frame(g)->prevframe;
                assert(mid && bender_stack_frame(g->data + mid)->pc == fib->def->bytecode + 5);
                g->data[mid + 5] = bender_wrap_number(42);
            }
            finish(&p, 2);
            assert(same(p.result, bender_wrap_number(3)));
        } else {
            assert(resume(&p, 1, 0, 0, 0) == BENDER_SIGNAL_INTERRUPT);
            p.vm->stack_overflowed = p.frame->stack_overflowed = 1;
            assert(resume(&p, 1, 0, 0, 0) == BENDER_SIGNAL_ERROR);
            assert(same(p.result, bender_cstringv("fiber native stack overflow")));
            assert(!stats.poll[0] && !stats.poll[1]);
        }
        release(&p);
        ++differential_cases;
    }

    bender_debug_break(fib->def, 5);
    p = pair(bender_wrap_number(4), 64);
    assert(resume(&p, 0, 0, 0, 0) == BENDER_SIGNAL_DEBUG);
    assert(!p.native.entries);
    bender_debug_unbreak(fib->def, 5);
    finish(&p, 2);
    assert(same(p.result, bender_wrap_number(3)));
    release(&p);
    ++differential_cases;

    for (int kind = 1; kind <= 2; ++kind) {
        p = pair(bender_wrap_number(4), 64);
        assert(resume(&p, 20, 0, kind, 0) == BENDER_SIGNAL_OK);
        assert(same(p.result, bender_wrap_number(3)));
#ifndef FIB_REC_EXITS
        assert(ff_counts.gc[kind - 1] == 1);
#endif
        release(&p);
        ++differential_cases;
    }
}

static void refusals(BenderFunction *peer) {
    assert(!bender_native_register(peer, &fib_frame_code));
    uint32_t code[10];
    BenderFuncDef copied = *fib->def;
    BenderFunction clone = {.def = &copied};
    memcpy(code, copied.bytecode, sizeof code);
    copied.bytecode = code;
    copied.name = NULL;
    assert(bender_native_register(&clone, &fib_frame_code)); /* no name key */
    for (int i = 0; i < 10; ++i) {
        code[i] ^= UINT32_C(0x100);
        assert(!bender_native_register(&clone, &fib_frame_code));
        code[i] ^= UINT32_C(0x100);
    }
    ++copied.slotcount; assert(!bender_native_register(&clone, &fib_frame_code)); --copied.slotcount;
    ++copied.constants_length; assert(!bender_native_register(&clone, &fib_frame_code)); --copied.constants_length;
    ++copied.environments_length; assert(!bender_native_register(&clone, &fib_frame_code)); --copied.environments_length;
    ++copied.arity; assert(!bender_native_register(&clone, &fib_frame_code)); --copied.arity;
    copied.flags ^= BENDER_FUNCDEF_FLAG_VARARG; assert(!bender_native_register(&clone, &fib_frame_code));
    Pair p = pair(bender_wrap_number(8), 64);
    bender_vm.native_continuation = 0;
    finish(&p, 7);
    assert(!p.native.entries && same(p.result, bender_wrap_number(21)));
    bender_vm.native_continuation = 1;
    release(&p);
    p = pair(bender_wrap_number(8), 64);
    bender_profile_start();
    finish(&p, 7);
    bender_profile_stop();
    assert(!p.native.entries && same(p.result, bender_wrap_number(21)));
    release(&p);
}

static void queued_peer(BenderFunction *fn) {
    bender_vm.quantum = 1;
    bender_vm.quantum_inherit = 0;
    BenderFiber *worker = spawn(fib, 64, bender_wrap_number(20));
    BenderFiber *peer = spawn(fn, 64, bender_wrap_fiber(worker));
    start(worker, 0, 0);
    bender_schedule(worker, bender_wrap_nil());
    bender_schedule(peer, bender_wrap_nil());
    bender_loop();
    observed = NULL;
    assert(bender_fiber_status(peer) == BENDER_STATUS_DEAD && bender_fiber_status(worker) == BENDER_STATUS_DEAD);
    assert(same(worker->last_value, bender_wrap_number(6765)));
#ifdef FIB_REC_EXITS
    /* Without hooks, the executor's own parks are counted by NFF_COUNT. */
    assert(stats.park[0] + stats.park[1] + ff_counts.park[0] + ff_counts.park[1] == 109);
    assert(ff_counts.entries);
#else
    assert(stats.park[0] + stats.park[1] == 109 && ff_counts.entries);
#endif
    assert(same(peer->last_value, bender_wrap_number(7)));
    printf("{\"test\":\"queued-peer\",\"peers\":1,\"observed_pc\":%d,\"parks\":109,\"result\":6765,"
           "\"entries\":%u}\n", bender_unwrap_integer(peer->last_value), ff_counts.entries);
    bender_gcunroot(bender_wrap_fiber(peer));
    bender_gcunroot(bender_wrap_fiber(worker));
}

void fib_frame_proof(BenderFunction *fn, BenderFunction *peer, const char *path) {
    fib = fn;
#ifdef FIB_GEN_DESC
    fib_gen_code = fn->def->native_code;
    assert(fib_gen_code);
#endif
    vector(path);
    matrix();
    edges();
    assert(differential_cases == 1268);
    refusals(peer);
    printf("{\"test\":\"differential\",\"cases\":1268,\"arbitrary_pcs\":9,\"matched_resumes\":%u,"
           "\"matched_parks\":%u,\"matched_trace_words\":%zu,\"forced_call_gc\":1,\"forced_return_gc\":1,"
           "\"registration_refusals\":16,\"quantum_2_retry_witness\":[90,88]}\n",
           compared_resumes, compared_parks, compared_words);
    queued_peer(peer);
    free(words);
}

/* AI-authored, non-timed VM-vs-scratch-native differential harness. */
#include "state.h"
#include "fiber.h"
#include "fib-executor.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static BenderTable *env;
static BenderFunction *fib;
static BenderCFunction debug_stack;

static Bender lookup(const char *name) {
    Bender value;
    assert(bender_resolve(env, bender_csymbol(name), &value));
    return value;
}

static BenderFiber *spawn(Bender n) {
    BenderFiber *f = bender_fiber(fib, 64, 1, &n);
    assert(f);
    bender_gcroot(bender_wrap_fiber(f));
    return f;
}

static int same(Bender x, Bender y) {
    if (bender_type(x) != bender_type(y)) return 0;
    if (bender_checktype(x, BENDER_NUMBER)) return bender_u64(x) == bender_u64(y);
    return bender_equals(x, y);
}

static Bender field(Bender row, const char *key) {
    return bender_table_get(bender_unwrap_table(row), bender_ckeywordv(key));
}

static int same_frames(BenderFiber *a, BenderFiber *b) {
    assert(a->flags == b->flags && a->frame == b->frame && a->capacity == b->capacity);
    assert(a->stackstart == b->stackstart && a->stacktop == b->stacktop);
    for (int i = a->stackstart; i < a->stacktop; ++i)
        assert(same(a->data[i], b->data[i]));
    int depth = 0;
    for (int i = a->frame; i; ++depth) {
        BenderStackFrame *x = bender_stack_frame(a->data + i);
        BenderStackFrame *y = bender_stack_frame(b->data + i);
        assert(x->pc == y->pc && x->flags == y->flags && x->prevframe == y->prevframe);
        assert(x->func == fib && y->func == fib && !x->env && !y->env);
        for (int j = 0; j < fib->def->slotcount; ++j)
            assert(same(a->data[i + j], b->data[i + j]));
        i = x->prevframe;
    }
    return depth;
}

static BenderArray *inspect(BenderFiber *f) {
    Bender input = bender_wrap_fiber(f);
    Bender out = debug_stack(1, &input);
    bender_gcroot(out);
    return bender_unwrap_array(out);
}

static void check_debug_stack(BenderFiber *a, BenderFiber *b, int depth) {
    BenderArray *x = inspect(a), *y = inspect(b);
    assert(x->count == depth && y->count == depth);
    for (int i = 0; i < depth; ++i) {
        Bender xr = x->data[i], yr = y->data[i];
        const char *keys[] = {"pc", "source", "source-line", "source-column", "function", "name"};
        for (unsigned j = 0; j < sizeof keys / sizeof *keys; ++j)
            assert(same(field(xr, keys[j]), field(yr, keys[j])));
        BenderTable *xl = bender_unwrap_table(field(xr, "locals"));
        BenderTable *yl = bender_unwrap_table(field(yr, "locals"));
        assert(xl->count == yl->count && xl->count == 2);
        Bender n = bender_csymbolv("n"), fn = bender_csymbolv("fib");
        assert(same(bender_table_get(xl, n), bender_table_get(yl, n)));
        BenderArray *xs = bender_unwrap_array(field(xr, "slots"));
        BenderArray *ys = bender_unwrap_array(field(yr, "slots"));
        assert(xs->count == ys->count && xs->count == fib->def->slotcount);
        assert(same(bender_table_get(xl, fn), xs->data[1]));
        assert(same(bender_table_get(yl, fn), ys->data[1]));
        for (int j = 0; j < xs->count; ++j)
            assert(same(xs->data[j], ys->data[j]));
    }
    bender_gcunroot(bender_wrap_array(y));
    bender_gcunroot(bender_wrap_array(x));
}

typedef struct {
    BenderFiber *vm, *native;
    Bender out;
    unsigned parks[2], max_depth;
    uint64_t vm_calls, native_calls, fallback_calls, native_returns;
} Pair;

static Pair new_pair(Bender arg) {
    Pair p = {0};
    p.vm = spawn(arg);
    p.native = spawn(arg);
    memset(&fib_probe, 0, sizeof fib_probe);
    return p;
}

static void release_pair(Pair p) {
    bender_gcunroot(bender_wrap_fiber(p.vm));
    bender_gcunroot(bender_wrap_fiber(p.native));
}

static BenderSignal resume(Pair *p, int quantum, int force_interrupt) {
    BenderFiberStatus status = bender_fiber_status(p->vm);
    assert(status == bender_fiber_status(p->native));
    /* A NEW fiber uses a non-nil resume value as argv[0]. Only an already
     * parked call must ignore a supplied non-nil value. */
    Bender x, y, input = status == BENDER_STATUS_NEW ? bender_wrap_nil() : bender_wrap_number(9876.5);
    bender_vm.quantum = quantum != 0;
    fib->def->native_code = NULL; /* isolate only the interpreter arm */
    bender_vm.quantum_inherit = quantum;
    uint64_t before = bender_vm.native_interp_calls;
    if (force_interrupt) bender_interpreter_interrupt(NULL);
    BenderSignal sa = bender_continue(p->vm, input, &x);
    bender_gcroot(x);
    if (force_interrupt) bender_interpreter_interrupt_handled(NULL);
    p->vm_calls += bender_vm.native_interp_calls - before;
    int32_t left = bender_vm.quantum_remaining;
    fib->def->native_code = &fib_code; /* previously registered and verified */
    bender_vm.quantum_inherit = quantum;
    before = bender_vm.native_interp_calls;
    uint64_t native_before = bender_vm.native_continuations;
    uint64_t returns_before = bender_vm.native_returns;
    if (force_interrupt) bender_interpreter_interrupt(NULL);
    BenderSignal sb = bender_continue(p->native, input, &y);
    if (force_interrupt) bender_interpreter_interrupt_handled(NULL);
    p->fallback_calls += bender_vm.native_interp_calls - before;
    p->native_calls += bender_vm.native_continuations - native_before;
    p->native_returns += bender_vm.native_returns - returns_before;
    assert(sa == sb && same(x, y));
    assert(left == bender_vm.quantum_remaining); /* also checks failed-poll charge */
    assert(p->vm_calls == p->native_calls + p->fallback_calls);
    if (sa != BENDER_SIGNAL_OK) {
        unsigned depth = (unsigned)same_frames(p->vm, p->native);
        if (depth > p->max_depth) p->max_depth = depth;
        if (sa == BENDER_SIGNAL_INTERRUPT) {
            uint32_t *pc = bender_fiber_frame(p->vm)->pc;
            assert(pc == fib->def->bytecode + 5 || pc == fib->def->bytecode + 7);
            p->parks[pc == fib->def->bytecode + 7]++;
        }
    }
    p->out = y;
    bender_gcunroot(x);
    bender_vm.quantum = 0;
    return sa;
}

static void finish(Pair *p, int q, int normal_call1) {
    unsigned parks = 0;
    BenderSignal sig;
    while ((sig = resume(p, q, 0)) == BENDER_SIGNAL_INTERRUPT) {
        if (normal_call1) assert(p->vm->stacktop == p->vm->stackstart);
        assert(++parks < 10000);
        if (parks == 1 || parks == 7) {
            bender_collect();
            int depth = same_frames(p->vm, p->native);
            check_debug_stack(p->vm, p->native, depth);
        }
    }
    assert(sig == BENDER_SIGNAL_OK);
}

static void write_vector(const char *path) {
    FILE *f = fopen(path, "wb");
    assert(f);
    int expected = 0, next = 1;
    for (int n = 0; n <= 20; ++n) {
        Pair p = new_pair(bender_wrap_number(n));
        finish(&p, BENDER_QUANTUM_BUDGET, 1);
        assert(same(p.out, bender_wrap_number(expected)));
        uint64_t result = bender_u64(p.out);
        for (int i = 0; i < 8; ++i) assert(fputc((int)((result >> (8 * i)) & 255), f) != EOF);
        int sum = expected + next;
        expected = next;
        next = sum;
        if (n == 20) {
            unsigned p0 = p.parks[0], p1 = p.parks[1], parks = p0 + p1;
            assert(p.vm_calls == 21890 && p.native_calls > 0);
            assert(parks == (21890 - 1) / (BENDER_QUANTUM_BUDGET - 1));
            assert(p0 == fib_probe.parked_call[0] && p1 == fib_probe.parked_call[1]);
            assert(p.native_returns > 0 && p.native_returns <= p.vm_calls);
            printf("fib(20), quantum=%d: calls=21890 retries=%u/%u attempts=%u/%u max_park_depth=%u "
                   "native_frames=%u/%u vm_fallback=%llu native_returns=%llu\n",
                   BENDER_QUANTUM_BUDGET, p0, p1, 10945 + p0, 10945 + p1, p.max_depth,
                   fib_probe.entered_call[0], fib_probe.entered_call[1],
                   (unsigned long long)p.fallback_calls, (unsigned long long)p.native_returns);
        }
        release_pair(p);
    }
    assert(!fclose(f));
}

static Bender other_callee(int32_t argc, Bender *argv) {
    assert(argc == 1);
    return argv[0];
}

static void edge_cases(void) {
    Pair p = new_pair(bender_wrap_number(10));
    /* q=1 cannot make progress at a call; retry exact same PC with no push.
     * Then test auto_suspend and allow real quantum=2 progress. */
    assert(resume(&p, 1, 0) == BENDER_SIGNAL_INTERRUPT);
    assert(resume(&p, 1, 0) == BENDER_SIGNAL_INTERRUPT);
    assert(resume(&p, 2, 1) == BENDER_SIGNAL_INTERRUPT);
    assert(fib_probe.parked_call[0] == 3);
    finish(&p, 2, 1);
    assert(same(p.out, bender_wrap_number(55)));
    assert(p.vm_calls == 176 && p.parks[0] + p.parks[1] == 178);
    printf("fib(10), forced retry/auto_suspend then quantum=2: parks=%u/%u native_parks=%u/%u depth=%u\n",
           p.parks[0], p.parks[1], fib_probe.parked_call[0], fib_probe.parked_call[1], p.max_depth);
    release_pair(p);

    p = new_pair(bender_wrap_number(12));
    assert(resume(&p, 18, 0) == BENDER_SIGNAL_INTERRUPT);
    p.vm->maxstack = p.vm->stacktop;
    p.native->maxstack = p.native->stacktop;
    assert(resume(&p, 1, 0) == BENDER_SIGNAL_INTERRUPT);
    assert(p.vm->stacktop == p.vm->stackstart);
    assert(resume(&p, 2, 0) == BENDER_SIGNAL_ERROR);
    assert(same(p.out, bender_cstringv("stack overflow")));
    assert(p.vm->stacktop == p.vm->stackstart + 1 && fib_probe.limit >= 2);
    release_pair(p);

    p = new_pair(bender_wrap_number(4));
    assert(resume(&p, 1, 0) == BENDER_SIGNAL_INTERRUPT);
    bender_fiber_push(p.vm, bender_wrap_number(42));
    bender_fiber_push(p.native, bender_wrap_number(42));
    assert(resume(&p, 1, 0) == BENDER_SIGNAL_INTERRUPT);
    assert(p.vm->stacktop == p.vm->stackstart + 1);
    assert(resume(&p, 2, 0) == BENDER_SIGNAL_ERROR);
    assert(bender_checktype(p.out, BENDER_STRING) &&
           strstr((const char *)bender_unwrap_string(p.out), "called with 2 arguments, expected 1"));
    assert(p.vm->stacktop == p.vm->stackstart + 2 && fib_probe.pending >= 2);
    release_pair(p);

    p = new_pair(bender_wrap_number(4));
    assert(resume(&p, 1, 0) == BENDER_SIGNAL_INTERRUPT);
    bender_fiber_setcapacity(p.vm, p.vm->stacktop);
    bender_fiber_setcapacity(p.native, p.native->stacktop);
    finish(&p, 4, 1);
    assert(same(p.out, bender_wrap_number(3)) && fib_probe.capacity > 0);
    release_pair(p);

    p = new_pair(bender_wrap_number(4));
    assert(resume(&p, 1, 0) == BENDER_SIGNAL_INTERRUPT);
    p.vm->data[p.vm->frame + 1] = bender_wrap_cfunction(other_callee);
    p.native->data[p.native->frame + 1] = bender_wrap_cfunction(other_callee);
    finish(&p, 2, 1);
    assert(same(p.out, bender_wrap_number(5)) && fib_probe.identity >= 2);
    release_pair(p);

    bender_debug_break(fib->def, 5);
    p = new_pair(bender_wrap_number(4));
    assert(resume(&p, 0, 0) == BENDER_SIGNAL_DEBUG);
    assert(!fib_probe.entered);
    bender_debug_unbreak(fib->def, 5);
    finish(&p, 4, 1);
    assert(same(p.out, bender_wrap_number(3)));
    release_pair(p);

    bender_vm.native_continuation = 0;
    p = new_pair(bender_wrap_number(8));
    finish(&p, 7, 1);
    assert(same(p.out, bender_wrap_number(21)));
    assert(!p.native_calls && fib_probe.refused_call[0] > 0 && fib_probe.refused_call[1] > 0);
    release_pair(p);
    bender_vm.native_continuation = 1;

    bender_profile_start();
    p = new_pair(bender_wrap_number(8));
    finish(&p, 0, 1);
    assert(same(p.out, bender_wrap_number(21)) && !fib_probe.entered && !p.native_calls);
    release_pair(p);
    bender_profile_stop();

    const double inputs[] = {-0.0, -4, 1.75, 4.5, 21};
    for (unsigned i = 0; i < sizeof inputs / sizeof *inputs; ++i) {
        p = new_pair(bender_wrap_number(inputs[i]));
        finish(&p, BENDER_QUANTUM_BUDGET, 1);
        assert(fib_probe.numeric > 0);
        if (i < 3) assert(same(p.out, bender_wrap_number(inputs[i])));
        if (i == 4) assert(same(p.out, bender_wrap_number(10946)));
        release_pair(p);
    }
    puts("overflow, pending args, exhausted capacity, live-callee guard, breakpoint, "
         "disabled continuation, profile and numeric fallback agree");
}

int main(int argc, char **argv) {
    assert(argc == 3 || argc == 4);
    bender_init();
    bender_vm.quantum = 0;
    env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    FILE *src = fopen(argv[1], "rb");
    assert(src && !fseek(src, 0, SEEK_END));
    long n = ftell(src);
    assert(n > 0 && !fseek(src, 0, SEEK_SET));
    char *source = calloc((size_t)n + 1, 1);
    assert(source && fread(source, 1, (size_t)n, src) == (size_t)n && !fclose(src));
    assert(bender_dostring(env, source, argv[1], NULL) == BENDER_SIGNAL_OK);
    free(source);
    fib = bender_unwrap_function(lookup("fib"));
    debug_stack = bender_unwrap_cfunction(lookup("debug/stack"));
    assert(!bender_native_register(bender_unwrap_function(lookup("qsort!")), &fib_code));
    if (argc == 4) {
        assert(!strcmp(argv[3], "--stock"));
        assert(!bender_native_register(fib, &fib_code));
        puts("unmodified registry rejects exact LDS definition");
    } else {
        assert(bender_native_register(fib, &fib_code));
        write_vector(argv[2]);
        edge_cases();
    }
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
}

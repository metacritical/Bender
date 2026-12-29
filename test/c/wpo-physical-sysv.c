/* AI-authored execution oracle for suite-wpo-physical-sysv.ben. */
#include <assert.h>
#include <bender.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "fixture.h"

typedef int (*Entry)(const BenderSsaMachineContext *, Bender, int32_t,
                     const Bender *, double *, int32_t *);

static uint64_t bits(double n) {
    uint64_t result;
    memcpy(&result, &n, sizeof result);
    return result;
}

static uint32_t read_mxcsr(void) {
    uint32_t value;
    __asm__ volatile("stmxcsr %0" : "=m"(value) :: "memory");
    return value;
}

static uint16_t read_x87_control(void) {
    uint16_t value;
    __asm__ volatile("fnstcw %0" : "=m"(value) :: "memory");
    return value;
}

static uint16_t read_x87_status(void) {
    uint16_t value;
    __asm__ volatile("fnstsw %0" : "=am"(value) :: "memory");
    return value;
}

static void miss_at(int line, Entry entry, const BenderSsaMachineContext *context, Bender fn,
                    int argc, const Bender *argv) {
    double out = -0.0;
    int32_t polls = -99;
    uint32_t mxcsr = read_mxcsr();
    uint16_t control = read_x87_control();
    uint16_t status = read_x87_status();
    int hit = entry(context, fn, argc, argv, &out, &polls);
    if (hit) fprintf(stderr, "unexpected hit at line %d (MXCSR=%#x, x87=%#x)\n", line, mxcsr, control);
    assert(!hit);
    assert(bits(out) == bits(-0.0) && polls == -99);
    assert(read_mxcsr() == mxcsr);
    assert(read_x87_control() == control && read_x87_status() == status);
}
#define miss(...) miss_at(__LINE__, __VA_ARGS__)

#ifndef SSA_SYSV_TEST_FALLBACK
static void write_mxcsr(uint32_t value) {
    __asm__ volatile("ldmxcsr %0" :: "m"(value) : "memory");
}

static void write_x87_control(uint16_t value) {
    __asm__ volatile("fldcw %0" :: "m"(value) : "memory");
}

static double vm(Bender fn, int argc, const Bender *argv) {
    Bender out;
    assert(bender_pcall(bender_unwrap_function(fn), argc, argv, &out, NULL) == BENDER_SIGNAL_OK);
    assert(bender_checktype(out, BENDER_NUMBER));
    return bender_unwrap_number(out);
}

static void checked_hit(Entry entry, const BenderSsaMachineContext *context, Bender fn,
                        int argc, const Bender *argv, int32_t expected_polls) {
    /* Start both executions with the same clean SSE exception flags.
       Otherwise sticky bits from the VM can conceal missing exceptions. */
    const uint32_t before = read_mxcsr();
    const uint32_t clean = before & ~UINT32_C(0x3f);
    write_mxcsr(clean);
    const double want = vm(fn, argc, argv);
    const uint32_t expected = read_mxcsr();
    write_mxcsr(clean);
    double out = -9999;
    int32_t polls = -99;
    assert(entry(context, fn, argc, argv, &out, &polls));
    assert(read_mxcsr() == expected);
    write_mxcsr(before);
    assert(bits(out) == bits(want));
    assert(polls == expected_polls);
}

static void hit(Entry entry, Bender fn, int argc, const Bender *argv) {
    const BenderFunction *verified[] = {bender_unwrap_function(fn)};
    const BenderSsaMachineContext context = {verified, 1, NULL, NULL};
    checked_hit(entry, &context, fn, argc, argv, 0);
}

typedef struct {
    int32_t limit;
    int32_t last;
    int32_t calls;
    int refuse_final;
    uint32_t first_mxcsr;
} PollProbe;

static int poll_room(void *user, int32_t count) {
    PollProbe *probe = user;
    int repeated = count == probe->last;
    assert(count > 0 && (repeated || count == probe->last + 1));
    if (!probe->calls) probe->first_mxcsr = read_mxcsr();
    ++probe->calls;
    probe->last = count;

    /* Overwrite the caller's red zone and volatile registers. The aligned
       stack store also exercises the raw body's SysV call alignment. */
    _Alignas(16) volatile uint64_t stack[32];
    for (unsigned i = 0; i < 32; i++) stack[i] = UINT64_C(0x123456789abcdef0);
    __asm__ volatile(
        "pxor %%xmm0, %%xmm0\n\tmovaps %%xmm0, %0\n\t"
        "pxor %%xmm1, %%xmm1\n\tpxor %%xmm2, %%xmm2\n\tpxor %%xmm3, %%xmm3\n\t"
        "pxor %%xmm4, %%xmm4\n\tpxor %%xmm5, %%xmm5\n\tpxor %%xmm6, %%xmm6\n\t"
        "pxor %%xmm7, %%xmm7\n\tpxor %%xmm8, %%xmm8\n\tpxor %%xmm9, %%xmm9\n\t"
        "pxor %%xmm10, %%xmm10\n\tpxor %%xmm11, %%xmm11\n\tpxor %%xmm12, %%xmm12\n\t"
        "pxor %%xmm13, %%xmm13\n\tpxor %%xmm14, %%xmm14\n\tpxor %%xmm15, %%xmm15\n\t"
        "xor %%eax, %%eax\n\txor %%ecx, %%ecx\n\txor %%edx, %%edx\n\t"
        "xor %%edi, %%edi\n\txor %%esi, %%esi\n\t"
        "xor %%r8d, %%r8d\n\txor %%r9d, %%r9d\n\txor %%r10d, %%r10d\n\txor %%r11d, %%r11d"
        : "=m"(stack) ::
        "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7",
        "xmm8", "xmm9", "xmm10", "xmm11", "xmm12", "xmm13", "xmm14", "xmm15",
        "rax", "rcx", "rdx", "rdi", "rsi", "r8", "r9", "r10", "r11", "cc");
    return count <= probe->limit && !(repeated && probe->refuse_final);
}

static void deferred_loop_checks(Bender fn) {
    const BenderFunction *verified[] = {bender_unwrap_function(fn)};
    PollProbe probe;
    const BenderSsaMachineContext context = {verified, 1, poll_room, &probe};
    const BenderSsaMachineContext no_room = {verified, 1, NULL, NULL};
    Bender args[] = {bender_wrap_number(0), bender_wrap_number(5),
                     bender_wrap_number(1), bender_wrap_number(131073)};
    const int32_t trips[] = {0, 1, 3, 12, 65536};
    for (size_t i = 0; i < sizeof trips / sizeof *trips; i++) {
        int32_t n = trips[i];
        probe = (PollProbe){.limit = n};
        args[0] = bender_wrap_number(n);
        checked_hit(bender_ssa_sysv, &context, fn, 4, args, n);
        assert(probe.last == n && probe.calls == (n ? n + 1 : 0));
    }

    args[0] = bender_wrap_number(65537);
    probe = (PollProbe){.limit = 70000};
    miss(bender_ssa_sysv, &context, fn, 4, args);
    assert(probe.last == 65536 && probe.calls == 65536); /* Hard cap before the callback. */

    args[0] = bender_wrap_number(3);
    args[3] = bender_wrap_number(3);
    miss(bender_ssa_sysv, &no_room, fn, 4, args);
    const uint32_t before = read_mxcsr();
    write_mxcsr(UINT32_C(0x1f80) | 0x10); /* Start with a pre-existing underflow flag. */
    probe = (PollProbe){.limit = 1};
    miss(bender_ssa_sysv, &context, fn, 4, args);
    assert(probe.last == 2 && probe.calls == 2); /* Refuse on the second edge. */
    assert(probe.first_mxcsr & 0x20); /* First body execution raised inexact. */

    probe = (PollProbe){.limit = 3, .refuse_final = 1};
    miss(bender_ssa_sysv, &context, fn, 4, args);
    assert(probe.last == 3 && probe.calls == 4); /* All edges passed; the recheck failed. */
    assert(probe.first_mxcsr & 0x20);

    args[0] = bender_wrap_number(4);
    probe = (PollProbe){.limit = 4};
    miss(bender_ssa_sysv, &context, fn, 4, args);
    assert(probe.last == 3 && probe.calls == 3); /* Fourth division sees zero before its poll. */
    assert(probe.first_mxcsr & 0x20);
    write_mxcsr(before);
}

static void trained_loop_checks(Bender fn) {
    const BenderFunction *verified[] = {bender_unwrap_function(fn)};
    PollProbe probe;
    const BenderSsaMachineContext context = {verified, 1, poll_room, &probe};
    const int32_t trips = 3;
    for (int truthy = 0; truthy <= 1; truthy++) {
        const Bender args[] = {bender_wrap_boolean(truthy), bender_wrap_number(trips)};
        probe = (PollProbe){.limit = trips};
        checked_hit(bender_ssa_sysv_trained, &context, fn, 2, args, trips);
        assert(probe.last == trips && probe.calls == trips + 1);
    }
}

static void fp_checks(Bender fn, const BenderSsaMachineContext *context) {
    Bender args[] = {bender_wrap_number(DBL_MAX), bender_wrap_number(2),
                     bender_wrap_number(1), bender_wrap_number(-0.0)};
    uint32_t mxcsr = read_mxcsr();
    uint16_t control = read_x87_control();
    const uint32_t nearest = UINT32_C(0x1f80);
    write_mxcsr(nearest | 0x10); /* Preserve pre-existing underflow on miss. */
    assert(read_mxcsr() == (nearest | 0x10));
    miss(bender_ssa_sysv_leaf, context, fn, 4, args); /* Roll back overflow. */
    assert(isinf(vm(fn, 4, args))); /* Replay division by negative zero. */
    args[3] = bender_wrap_number(0.0);
    write_mxcsr(nearest);
    miss(bender_ssa_sysv_leaf, context, fn, 4, args);
    args[3] = bender_wrap_number(1);
    args[2] = bender_wrap_number(-INFINITY);
    miss(bender_ssa_sysv_leaf, context, fn, 4, args); /* Roll back invalid. */
    args[2] = bender_wrap_number(1);

    const uint32_t bad_mxcsr[] = {nearest | 0x8000, nearest | 0x40, nearest & ~UINT32_C(0x80)};
    for (size_t i = 0; i < sizeof bad_mxcsr / sizeof *bad_mxcsr; i++) {
        write_mxcsr(bad_mxcsr[i]);
        /* Rosetta can discard writes to unsupported FP control bits. */
        if (read_mxcsr() != nearest) miss(bender_ssa_sysv_leaf, context, fn, 4, args);
    }
    write_mxcsr(nearest | 0x2000);
    assert(read_mxcsr() == (nearest | 0x2000)); /* Rounding is always observable. */
    miss(bender_ssa_sysv_leaf, context, fn, 4, args);
    write_mxcsr(nearest);
    write_x87_control((uint16_t)(control | 0x400));
    if (read_x87_control() != control) miss(bender_ssa_sysv_leaf, context, fn, 4, args);
    write_x87_control((uint16_t)(control & ~1));
    if (read_x87_control() != control) miss(bender_ssa_sysv_leaf, context, fn, 4, args);
    write_x87_control(control);

    const Bender bad_numbers[] = {bender_wrap_number(NAN), bender_wrap_true(),
                                  bender_nanbox_from_bits(UINT64_C(0x7ff0000000000001))};
    for (size_t i = 0; i < sizeof bad_numbers / sizeof *bad_numbers; i++) {
        args[0] = bad_numbers[i];
        miss(bender_ssa_sysv_leaf, context, fn, 4, args);
    }
    args[0] = bender_wrap_number(DBL_MAX);
    write_mxcsr(nearest | 0x10);
    double out;
    int32_t polls;
    assert(bender_ssa_sysv_leaf(context, fn, 4, args, &out, &polls));
    assert((read_mxcsr() & 0x18) == 0x18 && isinf(out) && polls == 0);
    write_mxcsr(mxcsr);
}
#endif

int main(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender bundle;
    assert(!bender_dostring(env, fixture, "machine-sysv.ben", &bundle));
    bender_gcroot(bundle);
    const Bender *f = bender_unwrap_tuple(bundle);
    const BenderFunction *leaf_fn[] = {bender_unwrap_function(f[0])};
    const BenderSsaMachineContext leaf = {leaf_fn, 1, NULL, NULL};
    Bender args[] = {bender_wrap_number(2), bender_wrap_number(3),
                     bender_wrap_number(4), bender_wrap_number(5)};

#ifdef SSA_SYSV_TEST_FALLBACK
    miss(bender_ssa_sysv_leaf, &leaf, f[0], 4, args);
#else
    hit(bender_ssa_sysv_leaf, f[0], 4, args);
    miss(bender_ssa_sysv_leaf, &leaf, f[0], 3, args);
    miss(bender_ssa_sysv_leaf, &leaf, f[0], 4, NULL);
    miss(bender_ssa_sysv_leaf, NULL, f[0], 4, args);
    Bender clone;
    assert(!bender_dostring(env, "(fn [x y z w] (/ (+ (* x y) z) w))", "clone.ben", &clone));
    bender_gcroot(clone);
    miss(bender_ssa_sysv_leaf, &leaf, clone, 4, args);

    const double leaf_cases[][4] = {
        {0x1.0000000000001p+0, 0x1.fffffffffffffp-1, -1, 1},
        {-0.0, 2, -0.0, 7}, {0x1p-1074, 1, -0.0, 1},
        {3.25, 9, 1, -11}, {INFINITY, 1, 0, 1}, {DBL_MAX, 2, -1, 3}
    };
    for (size_t i = 0; i < sizeof leaf_cases / sizeof *leaf_cases; i++) {
        for (unsigned j = 0; j < 4; j++) args[j] = bender_wrap_number(leaf_cases[i][j]);
        hit(bender_ssa_sysv_leaf, f[0], 4, args);
    }
    fp_checks(f[0], &leaf);
    hit(bender_ssa_sysv_constant, f[1], 0, NULL);

    const double alias_cases[][3] = {{5, -3, 7}, {-11, 2, -3}, {-0.0, 2, 0}, {3, INFINITY, 1}};
    for (size_t i = 0; i < sizeof alias_cases / sizeof *alias_cases; i++) {
        for (unsigned j = 0; j < 3; j++) args[j] = bender_wrap_number(alias_cases[i][j]);
        hit(bender_ssa_sysv_alias, f[2], 3, args);
    }
    const double endpoints[] = {-INFINITY, -4, -0.0, 0.0, 0x1p-1074, 3, INFINITY};
    for (size_t i = 0; i < sizeof endpoints / sizeof *endpoints; i++) {
        for (size_t j = 0; j < sizeof endpoints / sizeof *endpoints; j++) {
            Bender inputs[] = {bender_wrap_number(endpoints[i]), bender_wrap_number(endpoints[j])};
            hit(bender_ssa_sysv_comparisons, f[3], 2, inputs);
            hit(bender_ssa_sysv_reused, f[4], 2, inputs);
        }
    }

    const Bender conditions[] = {
        bender_wrap_true(), bender_wrap_false(), bender_wrap_nil(), bender_wrap_number(0.0),
        bender_ckeywordv("truthy"), bender_nanbox_from_payload(BENDER_NIL, 17),
        bender_nanbox_from_payload(BENDER_BOOLEAN, 2), bender_nanbox_from_payload(BENDER_BOOLEAN, 3)
    };
    for (size_t i = 0; i < sizeof conditions / sizeof *conditions; i++) {
        Bender inputs[] = {conditions[i], bender_wrap_number(5), bender_wrap_number(0.5)};
        hit(bender_ssa_sysv_copies, f[5], 3, inputs);
    }
    const BenderFunction *copy_fn[] = {bender_unwrap_function(f[5])};
    const BenderSsaMachineContext copies = {copy_fn, 1, NULL, NULL};
    Bender bad_copy[] = {bender_wrap_true(), bender_wrap_number(1), bender_wrap_nil()};
    miss(bender_ssa_sysv_copies, &copies, f[5], 3, bad_copy);
    bad_copy[0] = bender_wrap_false();
    miss(bender_ssa_sysv_copies, &copies, f[5], 3, bad_copy);

    uint32_t seed = 123456;
    for (unsigned run = 0; run < 500; run++) {
        Bender inputs[10];
        for (unsigned i = 0; i < 10; i++) {
            seed = seed * UINT32_C(1664525) + UINT32_C(1013904223);
            inputs[i] = bender_wrap_number(ldexp((double)((int64_t)seed - INT32_MAX), (int)(seed % 75) - 50));
        }
        hit(bender_ssa_sysv_spill, f[6], 10, inputs);
    }
    for (uint32_t pattern = 0; pattern < 1024; pattern++) {
        Bender mixed[20];
        for (unsigned i = 0; i < 10; i++) {
            mixed[i * 2] = bender_wrap_boolean((pattern >> i) & 1);
            mixed[i * 2 + 1] = bender_wrap_number(i * 13.25 - 17);
        }
        hit(bender_ssa_sysv_mixed, f[7], 20, mixed);
    }
    deferred_loop_checks(f[8]);
    trained_loop_checks(f[9]);
#endif

    bender_deinit();
    return 0;
}

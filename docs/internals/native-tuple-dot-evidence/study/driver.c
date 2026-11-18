/* AI-authored, user-directed bounded native tuple-dot benchmark driver. */
#include "state.h"
#include "fiber.h"
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifndef DOT_ATTRIBUTION
#error Explicit DOT_ATTRIBUTION setting required
#endif
#ifndef BENDER_NATIVE_TUPLE_DOT
#error Tuple-dot setting required
#endif
#ifndef DOT_NATIVE_C
#error Generated native source required
#endif

static BenderFunction *target;
#if DOT_ATTRIBUTION
static uint64_t dot_hits;
static void dot_hook(BenderFiber *f, BenderFuncDef *d, int pc) {
    if (!target || d != target->def || bender_fiber_frame(f)->func != target || pc != 2) exit(1);
    dot_hits++;
}
#define BENDER_NATIVE_TUPLE_DOT_HOOK(pc) dot_hook(f, d, pc)
#endif
#include DOT_NATIVE_C
extern void native_init(BenderTable *);
static const BenderNativeCode *code = &nx_1_code;

static void req(int x, const char *m) {
    if (!x) { fprintf(stderr, "tuple dot benchmark: %s\n", m); exit(1); }
}
static uint64_t bits(double x) { uint64_t u; memcpy(&u, &x, 8); return u; }
static uint64_t clk(void) {
    struct timespec t;
    req(!clock_gettime(CLOCK_MONOTONIC, &t), "clock");
    return (uint64_t)t.tv_sec * 1000000000ULL + (uint64_t)t.tv_nsec;
}
static char *src(const char *p) {
    FILE *f = fopen(p, "rb");
    req(f && !fseek(f, 0, SEEK_END), "source");
    long n = ftell(f); req(n >= 0, "size"); rewind(f);
    char *s = malloc((size_t)n + 1);
    req(s && fread(s, 1, (size_t)n, f) == (size_t)n, "read");
    fclose(f); s[n] = 0; return s;
}
static BenderFunction *look(BenderTable *e, const char *n) {
    Bender v;
    req(bender_resolve(e, bender_csymbol(n), &v) && bender_checktype(v, BENDER_FUNCTION), "lookup");
    return bender_unwrap_function(v);
}
static double call(BenderFiber *f, Bender *a, uint64_t eb) {
    Bender o;
    req(bender_fiber_reset(f, target, 3, a) == f, "reset");
    req(bender_continue(f, bender_wrap_nil(), &o) == BENDER_SIGNAL_OK &&
        bender_checktype(o, BENDER_NUMBER), "call");
    double x = bender_unwrap_number(o);
    req(isfinite(x) && bits(x) == eb, "bits");
    return x;
}
static void check_identity(void) {
    BenderFuncDef *d = target->def;
    req(d->arity == 3 && d->min_arity == 3 && d->max_arity == 3 &&
        d->flags == code->flags && d->slotcount == code->slotcount &&
        d->bytecode_length == code->length &&
        !memcmp(d->bytecode, code->words, (size_t)code->length * sizeof(uint32_t)) &&
        bender_native_matches(d, code), "descriptor identity");
}
static void check_fpcr(void) {
    uint64_t fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    req(fpcr == 0, "non-default FPCR");
}

int main(int argc, char **argv) {
    req(argc == 3, "usage: tuple-dot short|scan SOURCE");
    int scan = !strcmp(argv[1], "scan");
    req(scan || !strcmp(argv[1], "short"), "unknown case");
    const char *p = getenv("PREFLIGHT_ONLY");
    req(!p || !strcmp(p, "1"), "invalid preflight policy");
    int n = scan ? 4096 : 64;
    int reps = scan ? 512 : 12000;
    /* sum_j (j-7)(j-5) = 360, and .25*.125 = 1/32, so each block is 11.25. */
    double expected = 11.25 * (double)(n / 16);
    double expected_sum = expected * (double)reps;

    bender_init();
    req(!bender_native_registry_count() && !bender_vm.native_possible &&
        !bender_vm.profile_table && !bender_native_force_deopt, "unexpected VM policy");
    bender_vm.quantum = bender_vm.quantum_inherit = bender_vm.quantum_remaining = 0;
    check_fpcr();
    BenderTable *e = bender_core_env(NULL); bender_gcroot(bender_wrap_table(e));
    char *source = src(argv[2]);
    req(bender_dostring(e, source, argv[2], NULL) == BENDER_SIGNAL_OK, "source evaluation");
    free(source);
    target = look(e, "residency-tuple-dot");
    bender_gcroot(bender_wrap_function(target));
    req(!target->def->native_code, "early native attachment");
    check_identity();

    Bender *lb = bender_tuple_begin(n), *rb = NULL;
    req(lb != NULL, "tuple allocation");
    for (int k = 0; k < n; k++) lb[k] = bender_wrap_number(((k % 16) - 7) * 0.25);
    Bender lhs = bender_wrap_tuple(bender_tuple_end(lb));
    bender_gcroot(lhs);
    rb = bender_tuple_begin(n); req(rb != NULL, "tuple allocation");
    for (int k = 0; k < n; k++) rb[k] = bender_wrap_number(((k % 16) - 5) * 0.125);
    Bender rhs = bender_wrap_tuple(bender_tuple_end(rb));
    bender_gcroot(rhs);
    Bender a[3] = { lhs, rhs, bender_wrap_number(n) };
    BenderFiber *f = bender_fiber(target, 64, 3, a);
    req(f != NULL, "fiber allocation"); bender_gcroot(bender_wrap_fiber(f));

    native_init(e);
    req(bender_native_registry_count() == 1 && bender_vm.native_possible, "registry policy");
    double result = call(f, a, bits(expected));
    result = call(f, a, bits(expected));
    uint64_t elapsed = 0, loop = 0;
#if DOT_ATTRIBUTION
    uint64_t h0 = dot_hits;
#endif
    double sum = expected_sum;
    if (!p) {
        sum = 0;
#if !DOT_ATTRIBUTION
        uint64_t start = clk();
#endif
        for (int i = 0; i < reps; i++) { result = call(f, a, bits(expected)); sum += result; }
#if !DOT_ATTRIBUTION
        elapsed = clk() - start;
#else
        loop = dot_hits - h0;
#endif
    }
    req(bits(sum) == bits(expected_sum), "checksum bits");
    req(target->def->native_code == code, "selected descriptor not attached");
    check_identity(); check_fpcr();
    printf("{\"case\":\"%s\",\"setting\":%d,\"attribution\":%d,\"preflight_only\":%s,\"elapsed_ns\":",
           argv[1], BENDER_NATIVE_TUPLE_DOT, DOT_ATTRIBUTION, p ? "true" : "false");
    if (p || DOT_ATTRIBUTION) printf("null"); else printf("%" PRIu64, elapsed);
    printf(",\"calls\":%d,\"result_bits\":\"%016" PRIx64 "\",\"checksum_bits\":\"%016" PRIx64 "\",\"loop_hits\":%" PRIu64 "}\n",
           p ? 2 : reps + 2, bits(result), bits(sum), loop);
    bender_deinit();
    return 0;
}

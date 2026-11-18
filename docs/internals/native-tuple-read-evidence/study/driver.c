/* AI-authored, user-directed bounded native tuple-read benchmark driver. */
#include "state.h"
#include "fiber.h"
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifndef TUPLE_ATTRIBUTION
#error Explicit TUPLE_ATTRIBUTION setting required
#endif
#ifndef BENDER_NATIVE_TUPLE_READ
#error Tuple-read setting required
#endif
#ifndef TUPLE_NATIVE_C
#error Generated native source required
#endif

static BenderFunction *target;
#if TUPLE_ATTRIBUTION
static uint64_t tuple_hits;
static void tuple_hook(BenderFiber *f, BenderFuncDef *d, int pc) {
    if (!target || d != target->def || bender_fiber_frame(f)->func != target || pc != 2) exit(1);
    tuple_hits++;
}
#define BENDER_NATIVE_TUPLE_READ_HOOK(pc) tuple_hook(f, d, pc)
#endif
#include TUPLE_NATIVE_C
extern void native_init(BenderTable *);
static const BenderNativeCode *code = &nx_1_code;

static void req(int x, const char *m) {
    if (!x) { fprintf(stderr, "tuple benchmark: %s\n", m); exit(1); }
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
    req(bender_fiber_reset(f, target, 2, a) == f, "reset");
    req(bender_continue(f, bender_wrap_nil(), &o) == BENDER_SIGNAL_OK &&
        bender_checktype(o, BENDER_NUMBER), "call");
    double x = bender_unwrap_number(o);
    req(isfinite(x) && bits(x) == eb, "bits");
    return x;
}
static void check_identity(void) {
    BenderFuncDef *d = target->def;
    req(d->arity == 2 && d->min_arity == 2 && d->max_arity == 2 &&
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
    req(argc == 3, "usage: tuple-read short|scan SOURCE");
    int scan = !strcmp(argv[1], "scan");
    req(scan || !strcmp(argv[1], "short"), "unknown case");
    const char *p = getenv("PREFLIGHT_ONLY");
    req(!p || !strcmp(p, "1"), "invalid preflight policy");
    int n = scan ? 4096 : 64;
    int reps = scan ? 512 : 12000;
    double expected = (double)n / 8.0;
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
    target = look(e, "residency-tuple-fold");
    bender_gcroot(bender_wrap_function(target));
    req(!target->def->native_code, "early native attachment");
    check_identity();

    Bender *tb = bender_tuple_begin(n);
    req(tb != NULL, "tuple allocation");
    for (int k = 0; k < n; k++) tb[k] = bender_wrap_number(((k % 16) - 7) * 0.25);
    Bender tuple = bender_wrap_tuple(bender_tuple_end(tb));
    bender_gcroot(tuple);
    Bender a[2] = { tuple, bender_wrap_number(n) };
    BenderFiber *f = bender_fiber(target, 64, 2, a);
    req(f != NULL, "fiber allocation"); bender_gcroot(bender_wrap_fiber(f));

    native_init(e);
    req(bender_native_registry_count() == 1 && bender_vm.native_possible, "registry policy");
    double result = call(f, a, bits(expected));
    result = call(f, a, bits(expected));
    uint64_t elapsed = 0, loop = 0;
#if TUPLE_ATTRIBUTION
    uint64_t h0 = tuple_hits;
#endif
    double sum = expected_sum;
    if (!p) {
        sum = 0;
#if !TUPLE_ATTRIBUTION
        uint64_t start = clk();
#endif
        for (int i = 0; i < reps; i++) { result = call(f, a, bits(expected)); sum += result; }
#if !TUPLE_ATTRIBUTION
        elapsed = clk() - start;
#else
        loop = tuple_hits - h0;
#endif
    }
    req(bits(sum) == bits(expected_sum), "checksum bits");
    req(target->def->native_code == code, "selected descriptor not attached");
    check_identity(); check_fpcr();
    printf("{\"case\":\"%s\",\"setting\":%d,\"attribution\":%d,\"preflight_only\":%s,\"elapsed_ns\":",
           argv[1], BENDER_NATIVE_TUPLE_READ, TUPLE_ATTRIBUTION, p ? "true" : "false");
    if (p || TUPLE_ATTRIBUTION) printf("null"); else printf("%" PRIu64, elapsed);
    printf(",\"calls\":%d,\"result_bits\":\"%016" PRIx64 "\",\"checksum_bits\":\"%016" PRIx64 "\",\"loop_hits\":%" PRIu64 "}\n",
           p ? 2 : reps + 2, bits(result), bits(sum), loop);
    bender_deinit();
    return 0;
}

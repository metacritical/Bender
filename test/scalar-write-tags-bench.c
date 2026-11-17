/* AI-authored, user-directed verified scalar write-tags before/after full-call comparison.
 * Include the NORMAL callgraph native.c, with its native_init/publication intact.
 * Load/parse, publication, lazy attachment preflight and allocation are untimed.
 * Each timed call includes reset, argument passing, full preheader/loop/postlude,
 * continue, numeric/type/bit checks and checksum. No synthetic registration/IR.
 * PREFLIGHT_ONLY=1 takes a real full call but returns before any clock/repeat call.
 */
#include "state.h"
#include "fiber.h"
#include <errno.h>
#include <float.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef SCALAR_WRITE_TAGS_ACTIVATION
#define SCALAR_WRITE_TAGS_ACTIVATION 0
#endif
#ifndef SCALAR_WRITE_TAGS_REQUESTED
#error Explicit before/after write-tags-request setting required
#endif
#if SCALAR_WRITE_TAGS_REQUESTED != 0 && SCALAR_WRITE_TAGS_REQUESTED != 1
#error Write-tags request must be exactly zero or one
#endif
#if !defined(BENDER_NATIVE_SCALAR_WRITE_TAGS) || BENDER_NATIVE_SCALAR_WRITE_TAGS != SCALAR_WRITE_TAGS_REQUESTED
#error Compile-time write-tag selection must match the normally emitted source
#endif
#if !defined(BENDER_NATIVE_SCALAR_RANGE) || BENDER_NATIVE_SCALAR_RANGE != 0
#error Phase2 excludes the range optimization
#endif
#ifndef BENDER_NATIVE_TELEMETRY
#error Explicit telemetry setting required
#endif
#ifndef BENDER_NATIVE_EXECUTORS
#error Executor-enabled runtime required even for interpreter control
#endif
#if BENDER_NATIVE_TELEMETRY != SCALAR_WRITE_TAGS_ACTIVATION
#error Only the activation binary may enable telemetry
#endif
#if !defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP != 1
#error Verified scalar lowering must be enabled
#endif
#if defined(BENDER_NATIVE_NUMERIC_LOOP) && BENDER_NATIVE_NUMERIC_LOOP
#error The old weighted/numeric resident tier must remain disabled
#endif
#ifdef BENDER_NO_INTERPRETER_INTERRUPT
#error This study retains production interpreter/native polls
#endif
#ifdef __FAST_MATH__
#error Strict floating-point semantics required
#endif
#if FLT_EVAL_METHOD != 0
#error Binary64 evaluation required
#endif
#pragma STDC FP_CONTRACT OFF

static const char *names[4] = {
    "branch-weighted", "branch-extra", "branch-copy", "branch-root"
};
static const int arities[4] = {2, 2, 3, 3};
static BenderFunction *targets[4];
static void require(int condition, const char *message);
#if SCALAR_WRITE_TAGS_ACTIVATION
static uint64_t raw_hits[4], write_tag_hits[4];
static void source_hook(BenderFiber *f, BenderFuncDef *d, int pc) {
    static const int heads[4] = {2, 3, 3, 3};
    int found = -1;
    for (int k = 0; k < 4; k++)
        if (targets[k] && targets[k]->def == d) found = k;
    require(found >= 0, "raw hook did not name an exact loaded source FuncDef");
    require(bender_fiber_frame(f)->func == targets[found], "raw hook frame identity mismatch");
    require(pc == heads[found], "raw hook not at verified source loop header");
    raw_hits[found]++;
}
static void write_tag_hook(BenderFiber *f, BenderFuncDef *d, int pc) {
    /* Independent original source headers, not emitted proof metadata. */
    static const int sites[4] = {2, 3, 3, 3};
    int found = -1;
    for (int k = 0; k < 4; k++)
        if (targets[k] && targets[k]->def == d) found = k;
    require(found >= 0, "write-tag hook did not name an exact loaded source FuncDef");
    require(bender_fiber_frame(f)->func == targets[found], "write-tag hook frame identity mismatch");
    require(pc == sites[found], "write-tag hook not at independent expected certificate site");
    require(SCALAR_WRITE_TAGS_REQUESTED == 1, "baseline unexpectedly entered write-tag path");
    write_tag_hits[found]++;
}
#define BENDER_NATIVE_SCALAR_LOOP_HOOK(pc) source_hook(f, d, pc)
#define BENDER_NATIVE_SCALAR_WRITE_TAGS_HOOK(pc) write_tag_hook(f, d, pc)
#endif
#include SCALAR_WRITE_TAGS_NATIVE_C
/* These are the normal fixture IDs, NOT replacement descriptors. Build checks
 * the normal manifest; structural comparison below fails if source/IDs drift. */
static const BenderNativeCode *codes[4] = {&nx_1_code, &nx_2_code, &nx_3_code, &nx_4_code};

static void require(int condition, const char *message) {
    if (condition) return;
    fprintf(stderr, "scalar-write-tags harness: %s\n", message);
    exit(1);
}
static uint64_t number_bits(double x) {
    uint64_t bits;
    memcpy(&bits, &x, sizeof bits);
    return bits;
}
static uint64_t fpcr_value(void) {
#if defined(__aarch64__) || defined(__arm64__)
    uint64_t fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    return fpcr;
#else
#error This frozen comparison requires the Apple ARM64 FPCR
#endif
}
static uint64_t monotonic_ns(void) {
    struct timespec ts;
    require(!clock_gettime(CLOCK_MONOTONIC, &ts), "monotonic clock failed");
    return (uint64_t) ts.tv_sec * UINT64_C(1000000000) + (uint64_t) ts.tv_nsec;
}
static double parse_number(const char *text) {
    char *end;
    errno = 0;
    double x = strtod(text, &end);
    require(end != text && !*end && !errno && isfinite(x), "invalid finite numeric argument");
    return x;
}
static char *read_source(const char *path) {
    FILE *f = fopen(path, "rb");
    require(f != NULL, "cannot open actual source fixture");
    require(!fseek(f, 0, SEEK_END), "cannot seek source");
    long n = ftell(f);
    require(n >= 0 && n <= INT32_MAX, "invalid source size");
    rewind(f);
    char *source = malloc((size_t) n + 1);
    require(source != NULL, "cannot allocate source buffer");
    require(fread(source, 1, (size_t) n, f) == (size_t) n, "cannot read source");
    require(!fclose(f), "cannot close source");
    require(!memchr(source, 0, (size_t) n), "embedded NUL in source");
    source[n] = 0;
    return source;
}
static BenderFunction *lookup(BenderTable *env, const char *name) {
    Bender value;
    require(bender_resolve(env, bender_csymbol(name), &value), "missing source function");
    require(bender_checktype(value, BENDER_FUNCTION), "source function replaced by non-function");
    return bender_unwrap_function(value);
}
static void identity(int k) {
    BenderFuncDef *d = targets[k]->def;
    const BenderNativeCode *c = codes[k];
    require(d->flags == c->flags, "full source flags differ from normal descriptor");
    require(d->arity == arities[k] && d->arity == c->arity &&
            d->min_arity == c->min_arity && d->max_arity == c->max_arity &&
            d->min_arity == arities[k] && d->max_arity == arities[k], "arity identity mismatch");
    require(d->slotcount == c->slotcount && d->bytecode_length == c->length &&
            d->constants_length == c->constants_length, "source shape identity mismatch");
    require(!d->constants_length && !d->environments_length && !d->defs_length,
            "fixture unexpectedly acquired constants, nested defs or environments");
    require(!memcmp(d->bytecode, c->words, (size_t) c->length * sizeof(uint32_t)),
            "full actual source bytecode differs from normal descriptor");
    require(bender_native_matches(d, c), "generic full-definition descriptor identity failed");
}
/* All arithmetic is exact in binary64 for positive integer N <= 1M and scale
 * .25, including intermediate quarter-integer accumulators. This analytic
 * oracle is independent of generated C and includes the extra/root postlude. */
static double expected_result(int k, double n, double scale) {
    double cutoff = k == 2 ? 2 : 3;
    double m = n < cutoff ? n : cutoff;
    double a = m * (m - 1) - n * (n - 1) / 2;
    if (k == 3) return a;
    if (k == 1) return a * scale + a;
    return a * scale;
}
static double full_call(BenderFiber *fiber, BenderFunction *fn, int argc,
                        const Bender *args, uint64_t expected_bits) {
    require(bender_fiber_reset(fiber, fn, argc, args) == fiber, "fiber reset failed");
    Bender result;
    require(bender_continue(fiber, bender_wrap_nil(), &result) == BENDER_SIGNAL_OK,
            "full source function did not complete normally");
    require(bender_checktype(result, BENDER_NUMBER), "full source function returned non-number");
    double value = bender_unwrap_number(result);
    require(isfinite(value), "full source function returned nonfinite number");
    require(number_bits(value) == expected_bits, "full source function result bits mismatch");
    return value;
}
static void check_state(int native, int selected, uint64_t calls) {
    require(bender_vm.quantum == 0 && bender_vm.quantum_inherit == 0,
            "quantum must stay zero (poll service remains enabled)");
    require(bender_native_registry_count() == (native ? 4 : 0), "registry count changed");
    require(!!bender_vm.native_possible == native, "native_possible mode mismatch");
    for (int k = 0; k < 4; k++) {
        identity(k); /* Generic bender_native_matches proof also AFTER full calls. */
        require(targets[k]->def->native_code == (native && k == selected ? codes[k] : NULL),
                "lazy attachment identity or interpreter dormant control failed");
#if SCALAR_WRITE_TAGS_ACTIVATION
        require(raw_hits[k] == (native && k == selected ? calls : 0),
                "exact-source raw scalar region activation count mismatch");
        require(write_tag_hits[k] == (native && SCALAR_WRITE_TAGS_REQUESTED && k == selected ? calls : 0),
                "exact-source write-tag activation count mismatch");
#endif
    }
#if !SCALAR_WRITE_TAGS_ACTIVATION
    (void) calls;
#endif
}
static void print_counters(const uint64_t before[18]) {
    static const char *stat_names[18] = {
        "attach_attempts", "attach_attached", "attach_ambiguous", "attach_nomatch",
        "vm_exits", "continuations", "continuation_refusals", "native_returns",
        "interpreter_calls", "interpreter_dispatches", "allocations", "alloc_bytes",
        "barrier_calls", "gc_major", "gc_minor", "gc_fiber_minor", "gc_process_minor",
        "registry_overflows"
    };
    printf("\"runtime_counters\":{");
    for (int i = 0; i < 18; i++)
        printf("%s\"%s\":%" PRIu64, i ? "," : "", stat_names[i], bender_native_stat(i) - before[i]);
    printf("}");
}
static void print_descriptors(void) {
#if SCALAR_WRITE_TAGS_ACTIVATION
    const uint64_t entries[4] = {nx_1_entries, nx_2_entries, nx_3_entries, nx_4_entries};
    const uint64_t ops[4] = {nx_1_ops, nx_2_ops, nx_3_ops, nx_4_ops};
#endif
    printf("\"descriptors\":[");
    for (int k = 0; k < 4; k++) {
        BenderFuncDef *d = targets[k]->def;
        printf("%s{\"name\":\"%s\",\"id\":%d,\"arity\":%d,\"flags\":%" PRId32
               ",\"words\":%d,\"full_identity\":true,\"attached\":%s,\"raw_hooks\":",
               k ? "," : "", names[k], k + 1, d->arity, d->flags, d->bytecode_length,
               d->native_code ? "true" : "false");
#if SCALAR_WRITE_TAGS_ACTIVATION
        printf("%" PRIu64 ",\"scalar_hooks\":%" PRIu64 ",\"write_tag_hooks\":%" PRIu64
               ",\"range_hooks\":0,\"native_entries\":%" PRIu64 ",\"native_ops\":%" PRIu64,
               raw_hits[k], raw_hits[k], write_tag_hits[k], entries[k], ops[k]);
#else
        printf("null,\"scalar_hooks\":null,\"write_tag_hooks\":null,\"range_hooks\":null,"
               "\"native_entries\":null,\"native_ops\":null");
#endif
        printf("}");
    }
    printf("]");
}
static void report(int selected, const char *mode, double n, double scale, int reps,
                   int preflight, uint64_t elapsed, double result, double checksum,
                   double expected, double expected_checksum, uint64_t fpcr,
                   const uint64_t before[18]) {
    printf("{\"case\":\"%s\",\"mode\":\"%s\",\"n\":%.17g,\"scale\":%.17g,"
           "\"cutoff\":2,\"repetitions\":%d,\"preflight_only\":%s,\"elapsed_ns\":",
           names[selected], mode, n, scale, reps, preflight ? "true" : "false");
    if (preflight) printf("null"); else printf("%" PRIu64, elapsed);
    printf(",\"preflight\":%s,\"preflight_calls\":1,\"fp_policy\":\"finite-binary64\","
           "\"third_arg\":\"%s\",\"cutoff_bits\":", preflight ? "true" : "false",
           selected == 2 ? "cutoff" : selected == 3 ? "opaque" : "none");
    if (selected == 2) printf("\"4000000000000000\""); else printf("null");
    printf(",\"root_mode\":%s", selected == 3 ? "\"opaque\"" : "null");
    printf(",\"hooks_enabled\":%s,\"range_requested\":0,\"write_tags_requested\":%d",
           SCALAR_WRITE_TAGS_ACTIVATION ? "true" : "false", SCALAR_WRITE_TAGS_REQUESTED);
    printf(",\"actual_calls\":%" PRIu64 ",\"timed_calls\":%d,\"result\":%.17g,"
           "\"result_bits\":\"%016" PRIx64 "\",\"expected_result_bits\":\"%016" PRIx64 "\","
           "\"checksum\":%.17g,\"checksum_bits\":\"%016" PRIx64 "\","
           "\"expected_checksum_bits\":\"%016" PRIx64 "\",\"checksum_expected_only\":%s,"
           "\"telemetry\":%s,\"activation\":%s,\"registry_count\":%d,\"native_possible\":%d,"
           "\"quantum\":%d,\"polls_enabled\":true,\"fpcr\":\"%016" PRIx64 "\","
           "\"scalar_loop\":1,\"weighted_numeric_loop\":0,\"s4\":%d,",
           preflight ? UINT64_C(1) : (uint64_t) reps + 1, preflight ? 0 : reps,
           result, number_bits(result), number_bits(expected), checksum, number_bits(checksum),
           number_bits(expected_checksum), preflight ? "true" : "false",
           BENDER_NATIVE_TELEMETRY ? "true" : "false", SCALAR_WRITE_TAGS_ACTIVATION ? "true" : "false",
           bender_native_registry_count(), bender_vm.native_possible, bender_vm.quantum,
           fpcr, bender_native_s4);
    print_descriptors();
    printf(",");
    print_counters(before);
    printf("}\n");
}
int main(int argc, char **argv) {
    require(argc == 7, "usage: scalar-write-tags-bench CASE native|interpreter N SCALE REPS SOURCE");
    int selected = -1, native = !strcmp(argv[2], "native");
    for (int k = 0; k < 4; k++) if (!strcmp(argv[1], names[k])) selected = k;
    require(selected >= 0, "unknown full source function name");
    require(native || !strcmp(argv[2], "interpreter"), "invalid execution mode");
    double n = parse_number(argv[3]), scale = parse_number(argv[4]);
    double raw_reps = parse_number(argv[5]);
    require(n >= 1 && n <= 1000000 && floor(n) == n, "N must be positive integer <= 1000000");
    require(scale == 0.25, "this exact finite-FP comparison requires SCALE 0.25");
    require(raw_reps >= 1 && raw_reps <= INT_MAX && floor(raw_reps) == raw_reps,
            "REPS must be positive int32");
    int reps = (int) raw_reps;
    const char *preflight_env = getenv("PREFLIGHT_ONLY");
    require(!preflight_env || !strcmp(preflight_env, "0") || !strcmp(preflight_env, "1"),
            "PREFLIGHT_ONLY must be unset, 0 or 1");
    int preflight = preflight_env && !strcmp(preflight_env, "1");
    double expected = expected_result(selected, n, scale), expected_checksum = 0;
    for (int r = 0; r < reps; r++) expected_checksum += expected; /* OUTSIDE timing. */
    require(isfinite(expected_checksum), "expected checksum nonfinite");
    uint64_t expected_bits = number_bits(expected), fpcr = fpcr_value();
    /* ARM64: RMode[23:22], FZ[24], DN[25], trap enables[12:8], IDE[15].
     * Observe/reject a nondefault policy; never silently modify the FPCR. */
    const uint64_t fpcr_policy_mask = (UINT64_C(15) << 22) |
                                      (UINT64_C(31) << 8) | (UINT64_C(1) << 15);
    require(!(fpcr & fpcr_policy_mask), "nearest, nontrapping, gradual-underflow default FPCR required");

    bender_init();
    require(!bender_vm.native_possible && bender_native_registry_count() == 0,
            "fresh VM must start dormant with empty native registry");
    /* Protocol configuration: no scheduler quantum, with production polls kept.
     * Set all inherited/residual fields explicitly; runtime defaults may differ. */
    bender_vm.quantum = 0;
    bender_vm.quantum_inherit = 0;
    bender_vm.quantum_remaining = 0;
    require(bender_vm.quantum == 0 && bender_vm.quantum_inherit == 0, "configured quantum must be zero");
    require(bender_native_s1a == 1 && bender_native_s1b == 3 && bender_native_s3lite == 3 &&
            bender_native_s4 == 7 && !bender_native_force_deopt,
            "normal runtime native switches required; no forced deopt");
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    char *source = read_source(argv[6]);
    require(bender_dostring(env, source, argv[6], NULL) == BENDER_SIGNAL_OK, "actual source load failed");
    free(source); /* Keep fixture's source-answer banner on raw stdout. */
    require(!bender_vm.native_possible && bender_native_registry_count() == 0,
            "fixture top-level calls must execute before native publication");
    for (int k = 0; k < 4; k++) {
        targets[k] = lookup(env, names[k]);
        bender_gcroot(bender_wrap_function(targets[k]));
        require(!targets[k]->def->native_code, "fixture definition already has native attachment");
        identity(k);
    }
    if (native) native_init(env); /* Normal publication, NEVER explicit register. */
    for (int k = 0; k < 4; k++) {
        require(lookup(env, names[k]) == targets[k], "native_init replaced actual source binding");
        require(!targets[k]->def->native_code, "normal publication must leave attachment lazy");
    }
    require(bender_native_registry_count() == (native ? 4 : 0), "normal publication must publish exactly4");
    Bender root = bender_wrap_table(bender_table(1));
    bender_gcroot(root); /* Opaque heap input survives all reset/continue/GC boundaries. */
    bender_table_put(bender_unwrap_table(root), bender_ckeywordv("keep"), bender_ckeywordv("root"));
    Bender args[3] = {bender_wrap_number(n), bender_wrap_number(scale),
                     selected == 2 ? bender_wrap_number(2) : root};
    BenderFunction *fn = targets[selected];
    BenderFiber *fiber = bender_fiber(fn, 64, arities[selected], args);
    require(fiber != NULL, "cannot allocate full-call fiber");
    bender_gcroot(bender_wrap_fiber(fiber));
    uint64_t before[18];
    for (int i = 0; i < 18; i++) before[i] = bender_native_stat(i);
    double result = full_call(fiber, fn, arities[selected], args, expected_bits);
    check_state(native, selected, 1); /* One actual preflight; attaches on continue. */
    require(fpcr_value() == fpcr, "preflight changed FPCR");
    if (preflight) {
        report(selected, argv[2], n, scale, reps, 1, 0, result, expected_checksum,
               expected, expected_checksum, fpcr, before);
        bender_deinit();
        return 0; /* No clock read, no repeated full-call loop on this path. */
    }

    double checksum = 0;
    uint64_t start = monotonic_ns();
    for (int r = 0; r < reps; r++) {
        result = full_call(fiber, fn, arities[selected], args, expected_bits);
        checksum += result;
    }
    uint64_t elapsed = monotonic_ns() - start;
    require(isfinite(checksum) && number_bits(checksum) == number_bits(expected_checksum),
            "repeated-call numeric checksum bits mismatch");
    check_state(native, selected, (uint64_t) reps + 1);
    require(fpcr_value() == fpcr, "timed calls changed FPCR");
    report(selected, argv[2], n, scale, reps, 0, elapsed, result, checksum,
           expected, expected_checksum, fpcr, before);
    bender_deinit();
    return 0;
}

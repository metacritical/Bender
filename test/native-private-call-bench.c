/* AI-authored, user-directed real cross-call ABI full-function comparison.
 * ONE normal generated image and timed executable support all three modes.
 * Load/native_init/allocation + one cold attachment call + one preflight call
 * are outside timing. Each timed full call resets/passes arguments/continues,
 * checks numeric finite result bits and consumes its result into a checksum.
 * Boxed frames and PUSH/CALL/RETURN GC checks remain production-owned.
 */
#include "state.h"
#include "fiber.h"
#include <bender-native-private.h>
#include <errno.h>
#include <float.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef PRIVATE_BENCH_ACTIVATION
#define PRIVATE_BENCH_ACTIVATION 0
#endif
#ifndef BENDER_NATIVE_TELEMETRY
#error Explicit telemetry setting required
#endif
#if BENDER_NATIVE_TELEMETRY != PRIVATE_BENCH_ACTIVATION
#error Only the activation binary may enable telemetry
#endif
#ifndef BENDER_NATIVE_EXECUTORS
#error Executor-enabled runtime required even for interpreter control
#endif
#if !defined(BENDER_NATIVE_PRIVATE_CALLS) || BENDER_NATIVE_PRIVATE_CALLS != 1
#error Both public and private cores must be compiled into this one image
#endif
#if BENDER_NATIVE_SCALAR_LOOP || BENDER_NATIVE_NUMERIC_LOOP || BENDER_NATIVE_SCALAR_RANGE || BENDER_NATIVE_SCALAR_WRITE_TAGS
#error This study isolates the cross-call ABI, not scalar loop optimizations
#endif
#ifdef BENDER_NO_INTERPRETER_INTERRUPT
#error Production interpreter/native polls must remain enabled
#endif
#ifdef __FAST_MATH__
#error Strict floating-point semantics required
#endif
#if FLT_EVAL_METHOD != 0 || DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024
#error Binary64 evaluation required
#endif
#pragma STDC FP_CONTRACT OFF

static const char *names[4] = {
    "private-bench-add", "private-bench-sub", "private-bench-mul", "private-bench-caller"
};
static const char *cases[3] = {"add", "sub", "mul"};
static const double answers[3] = {5.75, 4.75, 3.625};
static BenderFunction *targets[4];
static int selected;
static void require(int condition, const char *message);
#if PRIVATE_BENCH_ACTIVATION
static uint64_t hook_hits[4][3], cold_hits[4][3], preflight_hits[4][3];
static void private_hook(BenderFiber *f, BenderFuncDef *d, int kind, int pc) {
    int found = -1;
    for (int k = 0; k < 4; k++) if (targets[k] && targets[k]->def == d) found = k;
    require(found >= 0 && bender_fiber_frame(f)->func == targets[found],
            "private hook did not identify exact loaded source definition and frame");
    require((kind == 0 && found == 3 && pc == 1) ||
            (kind == 1 && found == selected && pc == 0) ||
            (kind == 2 && found == 3 && pc == 3), "private hook target/original-PC mismatch");
    hook_hits[found][kind]++;
}
#define BENDER_NATIVE_PRIVATE_PREPARE_HOOK(pc) private_hook(f, d, 0, pc)
#define BENDER_NATIVE_PRIVATE_ARGS_HOOK(pc) private_hook(f, d, 1, pc)
#define BENDER_NATIVE_PRIVATE_TAKE_HOOK(pc) private_hook(f, d, 2, pc)
#endif
#include PRIVATE_BENCH_NATIVE_C
/* Normal fixture manifest IDs; these are NOT synthetic replacement descriptors. */
static const BenderNativeCode *codes[4] = {&nx_1_code, &nx_2_code, &nx_3_code, &nx_4_code};
static const BenderNativePrivateSpec *specs[4] = {
    &nx_1_private_spec, &nx_2_private_spec, &nx_3_private_spec, &nx_4_private_spec
};

static void require(int condition, const char *message) {
    if (condition) return;
    fprintf(stderr, "private-call benchmark: %s\n", message);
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
#error Frozen private-call comparison requires Apple ARM64 FPCR
#endif
}
static uint64_t monotonic_ns(void) {
    struct timespec ts;
    require(!clock_gettime(CLOCK_MONOTONIC, &ts), "monotonic clock failed");
    return (uint64_t) ts.tv_sec * UINT64_C(1000000000) + (uint64_t) ts.tv_nsec;
}
static int parse_calls(const char *text) {
    char *end;
    errno = 0;
    long n = strtol(text, &end, 10);
    require(end != text && !*end && !errno && n >= 1 && n <= 1000000,
            "CALLS must be positive integer <= 1000000");
    return (int) n;
}
static char *read_source(const char *path) {
    FILE *f = fopen(path, "rb");
    require(f != NULL && !fseek(f, 0, SEEK_END), "cannot open/seek actual fixture");
    long n = ftell(f);
    require(n >= 0 && n <= INT32_MAX, "invalid source size");
    rewind(f);
    char *source = malloc((size_t) n + 1);
    require(source != NULL, "cannot allocate source buffer");
    require(fread(source, 1, (size_t) n, f) == (size_t) n, "cannot read source");
    require(!fclose(f) && !memchr(source, 0, (size_t) n), "cannot close source or embedded NUL");
    source[n] = 0;
    return source;
}
static BenderFunction *lookup(BenderTable *env, const char *name) {
    Bender value;
    require(bender_resolve(env, bender_csymbol(name), &value), "missing actual source binding");
    require(bender_checktype(value, BENDER_FUNCTION), "source binding replaced by non-function");
    return bender_unwrap_function(value);
}
static uint64_t word_hash(BenderFuncDef *d) {
    /* FNV-1a over original uint32 words, canonical low byte first. */
    uint64_t hash = UINT64_C(14695981039346656037);
    for (int pc = 0; pc < d->bytecode_length; pc++)
        for (int b = 0; b < 4; b++) {
            hash ^= (d->bytecode[pc] >> (8 * b)) & 255;
            hash *= UINT64_C(1099511628211);
        }
    return hash;
}
static void identity(int k) {
    BenderFuncDef *d = targets[k]->def;
    const BenderNativeCode *c = codes[k];
    const BenderNativePrivateSpec *s = specs[k];
    int arity = k == 3 ? 3 : 2, length = k == 3 ? 5 : 2;
    require(d->flags == c->flags && d->arity == arity && c->arity == arity &&
            d->min_arity == arity && c->min_arity == arity &&
            d->max_arity == arity && c->max_arity == arity, "full flags/arity identity mismatch");
    require(d->slotcount == c->slotcount && d->bytecode_length == length && c->length == length &&
            d->constants_length == c->constants_length && !d->constants_length &&
            !d->environments_length && !d->defs_length && !d->named_args_count,
            "actual source shape mismatch");
    require(!memcmp(d->bytecode, c->words, (size_t) length * sizeof(uint32_t)) &&
            bender_native_matches(d, c), "generic full-definition descriptor identity failed");
    require(s->version == BENDER_NATIVE_PRIVATE_ABI_VERSION && s->size == sizeof *s &&
            s->code == c && s->execute && s->role == (uint32_t)(k == 3 ?
            BENDER_NATIVE_PRIVATE_CALLER : BENDER_NATIVE_PRIVATE_LEAF), "normal private sidecar identity failed");
    require(!(targets[k]->gc.flags & BENDER_FUNCFLAG_TRACE), "traced source function forbidden");
}
static double full_call(BenderFiber *fiber, const Bender args[3], uint64_t expected) {
    require(bender_fiber_reset(fiber, targets[3], 3, args) == fiber, "full caller reset failed");
    Bender result;
    require(bender_continue(fiber, bender_wrap_nil(), &result) == BENDER_SIGNAL_OK,
            "full cross-call function did not complete normally");
    require(bender_checktype(result, BENDER_NUMBER), "full caller returned non-number");
    double value = bender_unwrap_number(result);
    require(isfinite(value) && number_bits(value) == expected, "full caller numeric result bits mismatch");
    return value;
}
static void check_state(int native, int private_mode, uint64_t packet_calls) {
    require(bender_native_registry_count() == (native ? 4 : 0) &&
            !!bender_vm.native_possible == native, "native publication mode changed");
    require(bender_native_private_enabled() == private_mode, "private runtime enable changed");
    require(!bender_vm.quantum && !bender_vm.quantum_inherit && !bender_vm.profile_table &&
            bender_vm.native_continuation, "quantum/profile/continuation policy changed");
    for (int k = 0; k < 4; k++) {
        identity(k);
        require(targets[k]->def->native_code == (native && (k == selected || k == 3) ? codes[k] : NULL),
                "actual-source lazy attachment identity changed");
#if PRIVATE_BENCH_ACTIVATION
        for (int h = 0; h < 3; h++) {
            int relevant = (h == 1 ? k == selected : k == 3);
            require(hook_hits[k][h] == (private_mode && relevant ? packet_calls : 0),
                    "exact-source private packet hook total mismatch");
        }
#endif
    }
#if !PRIVATE_BENCH_ACTIVATION
    (void) packet_calls;
#endif
}
static void print_descriptors(void) {
    printf("\"descriptors\":[");
    for (int k = 0; k < 4; k++) {
        BenderFuncDef *d = targets[k]->def;
        printf("%s{\"name\":\"%s\",\"id\":%d,\"flags\":%" PRId32 ",\"arity\":%d,"
               "\"words\":%d,\"word_hash_fnv1a64\":\"%016" PRIx64 "\",\"full_identity\":true,"
               "\"sidecar_identity\":true,\"attached\":%s,\"hooks\":",
               k ? "," : "", names[k], k + 1, d->flags, d->arity, d->bytecode_length,
               word_hash(d), d->native_code ? "true" : "false");
#if PRIVATE_BENCH_ACTIVATION
        printf("{\"prepare\":%" PRIu64 ",\"args\":%" PRIu64 ",\"take\":%" PRIu64 "},"
               "\"cold_hooks\":[%" PRIu64 ",%" PRIu64 ",%" PRIu64 "],"
               "\"preflight_hooks\":[%" PRIu64 ",%" PRIu64 ",%" PRIu64 "],"
               "\"timed_hooks\":[%" PRIu64 ",%" PRIu64 ",%" PRIu64 "]",
               hook_hits[k][0], hook_hits[k][1], hook_hits[k][2],
               cold_hits[k][0], cold_hits[k][1], cold_hits[k][2],
               preflight_hits[k][0], preflight_hits[k][1], preflight_hits[k][2],
               hook_hits[k][0] - cold_hits[k][0] - preflight_hits[k][0],
               hook_hits[k][1] - cold_hits[k][1] - preflight_hits[k][1],
               hook_hits[k][2] - cold_hits[k][2] - preflight_hits[k][2]);
#else
        printf("null,\"cold_hooks\":null,\"preflight_hooks\":null,\"timed_hooks\":null");
#endif
        printf("}");
    }
    printf("]");
}
static void print_counters(const uint64_t before[18]) {
#if PRIVATE_BENCH_ACTIVATION
    static const char *names[18] = {
        "attach_attempts", "attach_attached", "attach_ambiguous", "attach_nomatch",
        "vm_exits", "continuations", "continuation_refusals", "native_returns",
        "interpreter_calls", "interpreter_dispatches", "allocations", "alloc_bytes",
        "barrier_calls", "gc_major", "gc_minor", "gc_fiber_minor", "gc_process_minor", "registry_overflows"
    };
    printf("\"runtime_counters\":{");
    for (int i = 0; i < 18; i++)
        printf("%s\"%s\":%" PRIu64, i ? "," : "", names[i], bender_native_stat(i) - before[i]);
    printf("}");
#else
    (void) before;
    printf("\"runtime_counters\":null");
#endif
}
static void report(const char *mode, int calls, int preflight, uint64_t elapsed,
                   double result, double checksum, double expected_checksum, uint64_t fpcr,
                   const uint64_t before[18]) {
    printf("{\"case\":\"%s\",\"mode\":\"%s\",\"calls\":%d,\"a\":2.25,\"b\":0.5,"
           "\"preflight_only\":%s,\"elapsed_ns\":", cases[selected], mode, calls,
           preflight ? "true" : "false");
    if (preflight) printf("null"); else printf("%" PRIu64, elapsed);
    printf(",\"attachment_calls\":1,\"preflight_calls\":1,\"actual_calls\":%" PRIu64
           ",\"timed_calls\":%d,\"result\":%.17g,\"result_bits\":\"%016" PRIx64 "\","
           "\"expected_result_bits\":\"%016" PRIx64 "\",\"checksum\":%.17g,"
           "\"checksum_bits\":\"%016" PRIx64 "\",\"expected_checksum_bits\":\"%016" PRIx64 "\","
           "\"checksum_expected_only\":%s,\"private_enabled\":%d,\"private_compiled\":1,"
           "\"telemetry\":%s,\"activation\":%s,\"hooks_enabled\":%s,\"registry_count\":%d,"
           "\"native_possible\":%d,\"fp_policy\":\"finite-binary64\",\"fpcr\":\"%016" PRIx64 "\","
           "\"quantum\":%d,\"polls_enabled\":true,\"call_gc_checks_expected\":3,"
           "\"boxed_frames_retained\":true,\"raw_packet_transport\":%s,",
           preflight ? UINT64_C(2) : (uint64_t) calls + 2, preflight ? 0 : calls,
           result, number_bits(result), number_bits(answers[selected]), checksum, number_bits(checksum),
           number_bits(expected_checksum), preflight ? "true" : "false", bender_native_private_enabled(),
           BENDER_NATIVE_TELEMETRY ? "true" : "false", PRIVATE_BENCH_ACTIVATION ? "true" : "false",
           PRIVATE_BENCH_ACTIVATION ? "true" : "false", bender_native_registry_count(),
           bender_vm.native_possible, fpcr, bender_vm.quantum,
           bender_native_private_enabled() ? "true" : "false");
    print_descriptors();
    printf(",");
    print_counters(before);
    printf("}\n");
}
int main(int argc, char **argv) {
    require(argc == 5, "usage: private-call-bench add|sub|mul public|private|interpreter CALLS SOURCE");
    selected = -1;
    for (int k = 0; k < 3; k++) if (!strcmp(argv[1], cases[k])) selected = k;
    require(selected >= 0, "unknown leaf arithmetic case");
    int private_mode = !strcmp(argv[2], "private"), native = strcmp(argv[2], "interpreter") != 0;
    require(private_mode || !strcmp(argv[2], "public") || !native, "invalid execution mode");
    int calls = parse_calls(argv[3]);
    const char *p = getenv("PREFLIGHT_ONLY");
    require(!p || !strcmp(p, "0") || !strcmp(p, "1"), "PREFLIGHT_ONLY must be unset, 0 or 1");
    int preflight = p && !strcmp(p, "1");
    uint64_t fpcr = fpcr_value();
    require(!(fpcr & ((UINT64_C(15) << 22) | (UINT64_C(31) << 8) | (UINT64_C(1) << 15))),
            "default nearest/nontrapping/gradual-underflow FPCR required");
    double expected_checksum = 0;
    for (int r = 0; r < calls; r++) expected_checksum += answers[selected]; /* Outside timer. */

    bender_init();
    bender_native_private_set_enabled(0); /* env PRIVATE_CALLS=1 does not activate fixture top-level calls. */
    require(!bender_vm.native_possible && !bender_native_registry_count() &&
            !bender_native_private_enabled(), "fresh VM must be native/private dormant");
    bender_vm.quantum = bender_vm.quantum_inherit = bender_vm.quantum_remaining = 0;
    require(!bender_vm.profile_table && bender_vm.native_continuation &&
            bender_native_s1a == 1 && bender_native_s1b == 3 && bender_native_s3lite == 3 &&
            bender_native_s4 == 7 && !bender_native_force_deopt, "production native defaults required");
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    char *source = read_source(argv[4]);
    require(bender_dostring(env, source, argv[4], NULL) == BENDER_SIGNAL_OK, "actual source load failed");
    free(source); /* Preserve actual fixture answer banner on raw stdout. */
    require(!bender_vm.native_possible && !bender_native_registry_count() &&
            !bender_native_private_enabled(), "source load unexpectedly activated native/private path");
    for (int k = 0; k < 4; k++) {
        targets[k] = lookup(env, names[k]);
        bender_gcroot(bender_wrap_function(targets[k]));
        require(!targets[k]->def->native_code, "source definition already attached");
        identity(k);
    }
    if (native) native_init(env); /* Normal registry AND private sidecar publication, no synthetic registration. */
    bender_native_private_set_enabled(private_mode);
    for (int k = 0; k < 4; k++)
        require(lookup(env, names[k]) == targets[k] && !targets[k]->def->native_code,
                "normal publication replaced source binding or eagerly attached");
    Bender args[3] = {bender_wrap_function(targets[selected]), bender_wrap_number(2.25), bender_wrap_number(0.5)};
    BenderFiber *fiber = bender_fiber(targets[3], 128, 3, args);
    require(fiber != NULL, "cannot allocate rooted caller fiber");
    bender_gcroot(bender_wrap_fiber(fiber));
    uint64_t before[18] = {0};
#if PRIVATE_BENCH_ACTIVATION
    for (int i = 0; i < 18; i++) before[i] = bender_native_stat(i);
#endif
    double result = full_call(fiber, args, number_bits(answers[selected])); /* Cold lazy attachment. */
    check_state(native, private_mode, 0);
#if PRIVATE_BENCH_ACTIVATION
    memcpy(cold_hits, hook_hits, sizeof cold_hits);
#endif
    result = full_call(fiber, args, number_bits(answers[selected])); /* Exactly one warm preflight. */
    check_state(native, private_mode, 1);
#if PRIVATE_BENCH_ACTIVATION
    for (int k = 0; k < 4; k++) for (int h = 0; h < 3; h++)
        preflight_hits[k][h] = hook_hits[k][h] - cold_hits[k][h];
#endif
    require(fpcr_value() == fpcr, "cold/preflight calls changed FPCR");
    if (preflight) {
        report(argv[2], calls, 1, 0, result, expected_checksum, expected_checksum, fpcr, before);
        bender_deinit();
        return 0; /* No clock read and no repeated full-call loop on this path. */
    }
    double checksum = 0;
    uint64_t start = monotonic_ns();
    for (int r = 0; r < calls; r++) {
        result = full_call(fiber, args, number_bits(answers[selected]));
        checksum += result;
    }
    uint64_t elapsed = monotonic_ns() - start;
    require(isfinite(checksum) && number_bits(checksum) == number_bits(expected_checksum),
            "repeated full-call checksum bits mismatch");
    check_state(native, private_mode, (uint64_t) calls + 1);
    require(fpcr_value() == fpcr, "timed full calls changed FPCR");
    report(argv[2], calls, 0, elapsed, result, checksum, expected_checksum, fpcr, before);
    bender_deinit();
    return 0;
}

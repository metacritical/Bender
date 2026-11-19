/* AI-authored, user-directed controlled source-function benchmark harness.
 * Same executable and source functions in both modes. Native mode explicitly
 * attaches generated frame descriptors, NOT Tier-A C wrappers or native_init.
 * Source compilation/attachment, fiber allocation, and printing are outside
 * elapsed_ns; reset/resume, result checks, call-bit recording, and checksum
 * accumulation are inside. Whole-process resource counters include all work. */
#include "state.h"
#include "fiber.h"
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 0
#endif
#ifndef BENDER_NATIVE_EXECUTORS
#error Study harness requires executor-enabled runtime even in interpreter mode
#endif
struct StudyDescriptor {
    const char *name;
    int id;
    const BenderNativeCode *code;
};
#include STUDY_NATIVE_C
#define STUDY_COUNT (sizeof(study_descriptors) / sizeof(study_descriptors[0]))
#define STUDY_STATS 18

static void fail(const char *message) {
    fprintf(stderr, "study harness: %s\n", message);
    exit(1);
}
static void require(int condition, const char *message) {
    if (!condition) fail(message);
}
static uint64_t monotonic_ns(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) fail("monotonic clock failed");
    return (uint64_t) ts.tv_sec * UINT64_C(1000000000) + (uint64_t) ts.tv_nsec;
}
static uint64_t number_bits(double x) {
    uint64_t bits;
    memcpy(&bits, &x, sizeof(bits));
    return bits;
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
    require(f != NULL, "cannot open source");
    require(!fseek(f, 0, SEEK_END), "cannot seek source");
    long n = ftell(f);
    require(n >= 0 && n <= INT32_MAX, "invalid source size");
    rewind(f);
    char *source = malloc((size_t) n + 1);
    require(source != NULL, "cannot allocate source buffer");
    require(fread(source, 1, (size_t) n, f) == (size_t) n, "cannot read source");
    require(!fclose(f), "cannot close source");
    require(memchr(source, 0, (size_t) n) == NULL, "embedded NUL in source");
    source[n] = 0;
    return source;
}
static BenderFunction *lookup(BenderTable *env, const char *name) {
    Bender value;
    require(bender_resolve(env, bender_csymbol(name), &value), "missing source binding");
    require(bender_checktype(value, BENDER_FUNCTION), "binding is not a source function");
    BenderFunction *fn = bender_unwrap_function(value);
    require(fn->def->arity == 2 && fn->def->min_arity == 2 && fn->def->max_arity == 2,
            "source function must retain fixed arity two");
    return fn;
}
static void snapshot(uint64_t stats[STUDY_STATS]) {
    for (int i = 0; i < STUDY_STATS; i++) stats[i] = bender_native_stat(i);
}
static void print_stat_deltas(const uint64_t before[STUDY_STATS]) {
    static const char *names[STUDY_STATS] = {
        "attach_attempts", "attach_attached", "attach_ambiguous", "attach_nomatch",
        "vm_exits", "continuations", "continuation_refusals", "native_returns",
        "interpreter_calls", "interpreter_dispatches", "allocations", "alloc_bytes",
        "barrier_calls", "gc_major", "gc_minor", "gc_fiber_minor", "gc_process_minor",
        "registry_overflows"
    };
    printf("\"runtime_counters\":{");
    for (int i = 0; i < STUDY_STATS; i++)
        printf("%s\"%s\":%" PRIu64, i ? "," : "", names[i], bender_native_stat(i) - before[i]);
    printf("}");
}
int main(int argc, char **argv) {
    require(argc == 7, "usage: study-bender CASE native|interpreter N SCALE REPS SOURCE");
    int native = !strcmp(argv[2], "native");
    require(native || !strcmp(argv[2], "interpreter"), "invalid execution mode");
    double n = parse_number(argv[3]), scale = parse_number(argv[4]);
    double raw_reps = parse_number(argv[5]);
    require(raw_reps >= 1 && raw_reps <= INT_MAX && floor(raw_reps) == raw_reps,
            "REPS must be a positive int32");
    int reps = (int) raw_reps, selected = -1;
    for (size_t i = 0; i < STUDY_COUNT; i++)
        if (!strcmp(argv[1], study_descriptors[i].name) ||
                !strcmp(argv[1], study_descriptors[i].name + 6)) selected = (int) i;
    require(selected >= 0, "unknown study case");
    if (selected < 6)
        require(n > 0 && floor(n) == n && n <= 2147483647.0,
                "top-level N must be a positive int32-valued double");
    require((size_t) reps <= SIZE_MAX / sizeof(uint64_t), "call-bits allocation overflow");
    uint64_t *call_bits = malloc((size_t) reps * sizeof(uint64_t));
    require(call_bits != NULL, "cannot allocate call-bits output");

    bender_init();
    bender_vm.quantum = 0;
    require(!bender_vm.native_possible && bender_native_registry_count() == 0,
            "fresh VM must start native-dormant with empty registry");
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    char *source = read_source(argv[6]);
    require(!bender_dostring(env, source, argv[6], NULL), "source load failed");
    free(source);
    require(!bender_vm.native_possible && bender_native_registry_count() == 0,
            "source load unexpectedly enabled native execution");
    BenderFunction *functions[STUDY_COUNT];
    int attached = 0;
    for (size_t i = 0; i < STUDY_COUNT; i++) {
        functions[i] = lookup(env, study_descriptors[i].name);
        require(functions[i]->def->native_code == NULL, "source function already has descriptor");
        bender_gcroot(bender_wrap_function(functions[i]));
        if (native && study_descriptors[i].code) {
            require(bender_native_register(functions[i], study_descriptors[i].code),
                    "exact emitted descriptor rejected for loaded source function");
            require(functions[i]->def->native_code == study_descriptors[i].code,
                    "attached descriptor identity mismatch");
            attached++;
        }
    }
    require(bender_native_registry_count() == 0, "controlled harness must never publish registry entries");
    if (native) {
        require(study_descriptors[selected].code != NULL, "selected top kernel refused emission");
        require(attached > 0 && bender_vm.native_possible, "native mode must explicitly activate descriptors");
    } else {
        require(attached == 0 && !bender_vm.native_possible, "interpreter mode must remain native-dormant");
    }
    Bender args[2] = {bender_wrap_number(n), bender_wrap_number(scale)};
    BenderFunction *fn = functions[selected];
    BenderFiber *fiber = bender_fiber(fn, 64, 2, args);
    require(fiber != NULL, "cannot allocate study fiber");
    bender_gcroot(bender_wrap_fiber(fiber));
    uint64_t before[STUDY_STATS], exit_before[256];
    snapshot(before);
    for (int i = 0; i < 256; i++) exit_before[i] = bender_native_exit_stat(i);
    double checksum = 0, result_value = 0;
    uint64_t start = monotonic_ns();
    for (int r = 0; r < reps; r++) {
        if (r) bender_fiber_reset(fiber, fn, 2, args);
        Bender result;
        BenderSignal signal = bender_continue(fiber, bender_wrap_nil(), &result);
        require(signal == BENDER_SIGNAL_OK, "kernel did not complete normally");
        require(bender_checktype(result, BENDER_NUMBER), "kernel returned non-number");
        result_value = bender_unwrap_number(result);
        require(isfinite(result_value), "kernel returned nonfinite number");
        call_bits[r] = number_bits(result_value);
        require(!r || call_bits[r] == call_bits[0], "kernel result changed between repetitions");
        checksum += result_value;
    }
    uint64_t elapsed = monotonic_ns() - start;
    require(isfinite(checksum), "nonfinite checksum");
    if (!native) {
        require(!bender_vm.native_possible, "interpreter run enabled native execution");
        for (size_t i = 0; i < STUDY_COUNT; i++)
            require(functions[i]->def->native_code == NULL, "interpreter run attached a descriptor");
    }
#if BENDER_NATIVE_TELEMETRY
    if (native) {
        int id = study_descriptors[selected].id;
        require(study_counter(id, 0) > 0 && study_counter(id, 1) > 0,
                "top kernel has no native region entries/ops");
        if (selected == 3 || selected == 4)
            require(study_counter(id, 2) > 0, "division/call kernel has no VM-boundary exits");
        if (selected == 4 || selected == 5) {
            int helper = selected == 4 ? 6 : 7;
            require(study_descriptors[helper].code != NULL && study_counter(helper, 0) > 0 &&
                    study_counter(helper, 1) > 0, "expected helper native activation absent");
        }
    } else {
        for (size_t i = 0; i < STUDY_COUNT; i++)
            require(!study_counter(study_descriptors[i].id, 0), "interpreter run entered native code");
    }
#endif
    printf("{\"case\":\"%s\",\"mode\":\"%s\",\"n\":%.17g,\"scale\":%.17g,"
           "\"repetitions\":%d,\"elapsed_ns\":%" PRIu64 ",\"result\":%.17g,"
           "\"result_bits\":\"%016" PRIx64 "\",\"checksum\":%.17g,\"checksum_bits\":\"%016" PRIx64 "\","
           "\"telemetry\":%s,\"native_possible\":%d,\"registered_descriptors\":%d,"
           "\"registry_count\":%d,\"call_bits\":[",
           study_descriptors[selected].name, argv[2], n, scale, reps, elapsed, result_value,
           call_bits[0], checksum, number_bits(checksum), BENDER_NATIVE_TELEMETRY ? "true" : "false",
           bender_vm.native_possible, attached, bender_native_registry_count());
    for (int r = 0; r < reps; r++) printf("%s\"%016" PRIx64 "\"", r ? "," : "", call_bits[r]);
    printf("],\"descriptors\":[");
    for (size_t i = 0; i < STUDY_COUNT; i++) {
        const struct StudyDescriptor *d = study_descriptors + i;
        printf("%s{\"name\":\"%s\",\"id\":%d,\"emitted\":%s,\"attached\":%s,"
               "\"entries\":%" PRIu64 ",\"ops\":%" PRIu64 ",\"vm_exits\":%" PRIu64
               ",\"fallbacks\":%" PRIu64 ",\"edges\":%" PRIu64 ",\"continuations\":%" PRIu64 "}",
               i ? "," : "", d->name, d->id, d->code ? "true" : "false",
               functions[i]->def->native_code ? "true" : "false", study_counter(d->id, 0),
               study_counter(d->id, 1), study_counter(d->id, 2), study_counter(d->id, 3),
               study_counter(d->id, 4), study_counter(d->id, 5));
    }
    printf("],\"exit_opcodes\":{");
    int comma = 0;
    for (int i = 0; i < 256; i++) {
        uint64_t delta = bender_native_exit_stat(i) - exit_before[i];
        if (delta) printf("%s\"%d\":%" PRIu64, comma++ ? "," : "", i, delta);
    }
    printf("},");
    print_stat_deltas(before);
    printf("}\n");
    free(call_bits);
    bender_gcunroot(bender_wrap_fiber(fiber));
    for (size_t i = 0; i < STUDY_COUNT; i++) bender_gcunroot(bender_wrap_function(functions[i]));
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
    return 0;
}

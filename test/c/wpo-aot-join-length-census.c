/* AI-authored linked execution witness for the emitted joined LEN frames. */
#include <bender.h>
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>

static void observe_event(BenderFuncDef *d, int32_t pc, int event);

/* Observe the generated sites without setting the VM work profiler, which
 * would itself make the private checkpoint refuse native entry. */
#define BENDER_NATIVE_RETIRE_CENSUS 1
#define bender_native_work_event observe_event
#ifdef JOIN_LENGTH_FORCE_VM
/* Keep native_init callable, but suppress both explicit and lazy attachment. */
#define bender_native_register(fn, code) ((void)(fn), (void)(code), 0)
#define bender_native_registry_add(code) ((void)(code))
#endif
#include "native.c"
#undef bender_native_work_event

#define MEMBER_(tag, suffix) tag##suffix
#define MEMBER(tag, suffix) MEMBER_(tag, suffix)

static const BenderNativeCode *const codes[] = {
    &MEMBER(GET_TAG, _code),
#ifdef LENGTH_TAG
    &MEMBER(LENGTH_TAG, _code), &MEMBER(MIXED_TAG, _code),
#endif
};
static BENDER_THREAD_LOCAL uint64_t hits[sizeof codes / sizeof *codes];
static BENDER_THREAD_LOCAL uint64_t misses[sizeof codes / sizeof *codes];

static void observe_event(BenderFuncDef *d, int32_t pc, int event) {
    if (event != BENDER_WORK_MACHINE_HIT && event != BENDER_WORK_MACHINE_MISS) return;
    for (unsigned i = 0; i < sizeof codes / sizeof *codes; ++i) {
        if (d->native_code != codes[i]) continue;
        assert(pc == 0);
        if (event == BENDER_WORK_MACHINE_HIT) ++hits[i];
        else ++misses[i];
        return;
    }
}

static void report(const char *name, unsigned i, uint64_t ops, const uint64_t *retired,
                   const uint8_t *overflow) {
    fprintf(stderr, "join-length-census %s %" PRIu64 " %" PRIu64 " %" PRIu64,
            name, hits[i], misses[i], ops);
    for (int pc = 0; pc < codes[i]->length; ++pc) {
        assert(!overflow[pc]);
        fprintf(stderr, " %" PRIu64, retired[pc]);
    }
    fputc('\n', stderr);
}

#define REPORT(name, tag, i) report(name, i, MEMBER(tag, _ops), \
                                     MEMBER(tag, _retired), MEMBER(tag, _retired_overflow))

__attribute__((destructor)) static void report_joins(void) {
    REPORT("get-join", GET_TAG, 0);
#ifdef LENGTH_TAG
    assert(codes[1]->length > 10 && (codes[1]->words[10] & 0xff) == JOP_LENGTH);
    assert(codes[2]->length > 16 && (codes[2]->words[12] & 0xff) == JOP_LENGTH &&
           (codes[2]->words[16] & 0xff) == JOP_LENGTH);
    REPORT("length-join", LENGTH_TAG, 1);
    REPORT("mixed-join", MIXED_TAG, 2);
#endif
}

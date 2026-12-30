/* AI-authored linked execution witness for the emitted pair-count frames. */
#include <bender.h>
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>

static void observe_event(BenderFuncDef *d, int32_t pc, int event);

/* Observe the real site events without enabling the VM's work profiler:
 * the GC checkpoint guard deliberately refuses when work sites are active. */
#define BENDER_NATIVE_RETIRE_CENSUS 1
#define bender_native_work_event observe_event
#ifdef PAIR_COUNT_VM
/* The image calls the registration cfunction during initialization. Keep
 * that binding, but reject both explicit and lazy executor attachment. */
#define bender_native_register(fn, code) ((void)(fn), (void)(code), 0)
#define bender_native_registry_add(code) ((void)(code))
#endif
#include "native.c"
#undef bender_native_work_event

#define MEMBER_(tag, suffix) tag##suffix
#define MEMBER(tag, suffix) MEMBER_(tag, suffix)

static const BenderNativeCode *const codes[] = {
    &MEMBER(COUNT_TAG, _code), &MEMBER(OBSERVE_TAG, _code), &MEMBER(SUM_TAG, _code)
};
static BENDER_THREAD_LOCAL uint64_t hits[3], misses[3], shared_hits[3], shared_misses[3];

static void observe_event(BenderFuncDef *d, int32_t pc, int event) {
    if (event != BENDER_WORK_MACHINE_HIT && event != BENDER_WORK_MACHINE_MISS) return;
    for (unsigned i = 0; i < sizeof codes / sizeof *codes; ++i) {
        if (d->native_code != codes[i]) continue;
        assert(pc == 0);
        const BenderFiber *fiber = bender_current_fiber();
        assert(fiber);
        if (event == BENDER_WORK_MACHINE_HIT) {
            ++hits[i];
            shared_hits[i] += !!fiber->shared_stack;
        } else {
            ++misses[i];
            shared_misses[i] += !!fiber->shared_stack;
        }
        return;
    }
}

static void report(const char *name, unsigned i, uint64_t ops,
                   const uint64_t *retired, const uint8_t *overflow, int length) {
    fprintf(stderr, "pair-count-census %s %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRIu64,
            name, hits[i], misses[i], shared_hits[i], shared_misses[i], ops);
    for (int pc = 0; pc < length; ++pc) {
        assert(!overflow[pc]);
        fprintf(stderr, " %" PRIu64, retired[pc]);
    }
    fputc('\n', stderr);
}

#define REPORT(name, tag, i) report(name, i, MEMBER(tag, _ops), \
    MEMBER(tag, _retired), MEMBER(tag, _retired_overflow), codes[i]->length)

__attribute__((destructor)) static void report_pair_counts(void) {
    REPORT("pair-count", COUNT_TAG, 0);
    REPORT("pair-observe", OBSERVE_TAG, 1);
    REPORT("pair-sum", SUM_TAG, 2);
}

/* AI-authored separate execution witness. No instrumentation in timed images. */
#define BENDER_NATIVE_RETIRE_CENSUS 1
#include "native.c"
#include <stdio.h>
#include <stdlib.h>

static void report_join(const char *name, uint64_t entries, uint64_t ops,
                        const uint64_t *retired, const uint8_t *overflow, int length) {
    fprintf(stderr, "join-census %s %llu %llu", name,
            (unsigned long long)entries, (unsigned long long)ops);
    for (int i = 0; i < length; ++i) {
        if (overflow[i]) abort();
        fprintf(stderr, " %llu", (unsigned long long)retired[i]);
    }
    fputc('\n', stderr);
}

#define REPORT(name, tag) report_join(name, tag##_entries, tag##_ops, tag##_retired, \
                                      tag##_retired_overflow, tag##_code.length)
#define EXPAND(name, tag) REPORT(name, tag)
__attribute__((destructor)) static void report(void) {
#ifdef JOIN_FIELDS
    EXPAND("swap-fields", JOIN_TAG);
    EXPAND("project-field", DIVIDE_TAG);
#else
    EXPAND("diamond", JOIN_TAG);
    EXPAND("divide-join", DIVIDE_TAG);
#endif
}

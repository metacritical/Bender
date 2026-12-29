/* AI-authored regression. From a Visual Studio Developer Command Prompt:
 * cl /nologo /std:c11 /O2 /W3 /Isrc\include /Isrc\conf test\c\msvc-atomics.c
 * msvc-atomics.exe
 * Run with x64 tools and with x86 tools to cover both size_t widths. */
#define BENDER_API
#include "../../src/core/platform_atomic.h"
#include <bender-native-inline.h>
#include <bender-native-helper.h>
#include <bender-native-rec.h>
#include <windows.h>
#include <stdio.h>

enum { THREAD_COUNT = 4, ITERATIONS = 10000 };

static BenderAtomicInt claimed;
BENDER_ATOMIC_U64_ALIGN static uint64_t winners;
BENDER_ATOMIC_U64_ALIGN static uint64_t count = UINT64_C(0xFFFFFFFF);

static DWORD WINAPI add_counts(LPVOID start) {
    if (WaitForSingleObject(start, 30000) != WAIT_OBJECT_0) return 1;
    if (bender_atomic_int_cas_acq_rel(&claimed, 0, 1))
        (void)bender_atomic_u64_fetch_add(&winners, 1, RELAXED);
    for (int i = 0; i < ITERATIONS; ++i)
        (void)bender_atomic_u64_fetch_add(&count, 1, RELAXED);
    return 0;
}

#define CHECK(expression) do { \
    if (!(expression)) { \
        fprintf(stderr, "line %d: %s\n", __LINE__, #expression); \
        return 1; \
    } \
} while (0)

int main(void) {
    BenderAtomicInt drain_signal = 0;
    CHECK(bender_atomic_int_exchange_sc(&drain_signal, 1) == 0);
    CHECK(bender_atomic_int_exchange_sc(&drain_signal, 1) == 1);
    bender_atomic_int_store_sc(&drain_signal, 0);
    CHECK(bender_atomic_int_load_sc(&drain_signal) == 0);

    BENDER_ATOMIC_U64_ALIGN uint64_t slot = 0;
    void *published = NULL;
    uint64_t word = UINT64_C(0x8000FFFF12345678);
    bender_atomic_u64_store(&slot, word, RELEASE);
    bender_atomic_ptr_store_release(&published, &slot);
    uint64_t *visible = bender_atomic_ptr_load_acquire(&published);
    CHECK(visible == &slot);
    CHECK(bender_atomic_u64_load(visible, ACQUIRE) == word);
    bender_atomic_ptr_store_release(&published, NULL);
    CHECK(bender_atomic_ptr_load_acquire(&published) == NULL);

    BENDER_ATOMIC_U64_ALIGN struct {
        size_t used;
        size_t neighbor;
    } budget = {0, 123};
    bender_atomic_size_store(&budget.used, SIZE_MAX, RELAXED);
    CHECK(bender_atomic_size_fetch_add(&budget.used, 1, SEQ_CST) == SIZE_MAX);
    CHECK(bender_atomic_size_load(&budget.used, ACQUIRE) == 0);
    CHECK(bender_atomic_size_fetch_add(&budget.used, (size_t)-1, SEQ_CST) == 0);
    CHECK(bender_atomic_size_load(&budget.used, ACQUIRE) == SIZE_MAX);
    CHECK(budget.neighbor == 123);

    HANDLE start = CreateEvent(NULL, TRUE, FALSE, NULL);
    CHECK(start != NULL);
    HANDLE workers[THREAD_COUNT];
    for (int i = 0; i < THREAD_COUNT; ++i) {
        workers[i] = CreateThread(NULL, 0, add_counts, start, 0, NULL);
        CHECK(workers[i] != NULL);
    }
    CHECK(SetEvent(start));
    CHECK(WaitForMultipleObjects(THREAD_COUNT, workers, TRUE, 30000) == WAIT_OBJECT_0);
    for (int i = 0; i < THREAD_COUNT; ++i) CloseHandle(workers[i]);
    CloseHandle(start);
    CHECK(bender_atomic_u64_load(&winners, RELAXED) == 1);
    CHECK(bender_atomic_u64_load(&count, RELAXED) == UINT64_C(0xFFFFFFFF) + THREAD_COUNT * ITERATIONS);
    bender_atomic_u64_store(&count, 0, RELAXED);
    CHECK(bender_atomic_u64_load(&count, RELAXED) == 0);
    CHECK(bender_atomic_u64_fetch_add(&count, (uint64_t)-1, RELAXED) == 0);
    CHECK(bender_atomic_u64_load(&count, RELAXED) == UINT64_MAX);
    return 0;
}

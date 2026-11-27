/* AI-authored internal scaffold tests; no executor uses this API. */
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#ifndef _WIN32
#include <pthread.h>
#include <unistd.h>
#include <sys/wait.h>
#include <signal.h>
#endif
#include "state.h"
#include "native_poll_v2.h"

#if BENDER_POLL_V2_HAVE_ISSUE && !defined(_WIN32)
#define THREADS 8
#define ISSUES 10000
static uint64_t ids[THREADS][ISSUES];
static void *issue_thread(void *arg) {
    size_t index = (size_t)arg;
    int i;
    for (i = 0; i < ISSUES; i++) {
        BenderPollV2Handle h;
        bender_poll_v2_generation_activate();
        assert(bender_poll_v2_open(2, sizeof(h), &h));
        ids[index][i] = h.generation;
    }
    bender_poll_v2_generation_clear();
    return NULL;
}
static int compare_u64(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}
static void concurrent_test(void) {
    pthread_t threads[THREADS];
    int i, status;
    pid_t child;
    for (i = 0; i < THREADS; i++)
        assert(!pthread_create(&threads[i], NULL, issue_thread, (void *)(size_t)i));
    child = fork(); assert(child >= 0);
    if (!child) {
        BenderPollV2Handle h;
        alarm(5);
        bender_poll_v2_generation_activate();
        _exit(bender_poll_v2_open(2, sizeof(h), &h) ? 0 : 1);
    }
    assert(waitpid(child, &status, 0) == child);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    for (i = 0; i < THREADS; i++) assert(!pthread_join(threads[i], NULL));
    qsort(ids, THREADS * ISSUES, sizeof(uint64_t), compare_u64);
    for (i = 1; i < THREADS * ISSUES; i++)
        assert(((uint64_t *)ids)[i] > ((uint64_t *)ids)[i-1]);
}
#endif
int main(void) {
#if !BENDER_POLL_V2_HAVE_ISSUE
    BenderPollV2Handle h;
    assert(!bender_init());
    assert(!bender_poll_v2_open(2, sizeof(h), &h));
    bender_deinit();
    return 0;
#else
    BenderPollV2Handle h, bad, old;
    BenderPollV2Result r, sentinel;
    BenderVM *saved;
    uint64_t previous = 0;
    uint32_t rng = 0x19a527u;
    int i, n;
    assert(!bender_poll_v2_open(2, sizeof(h), &h));
    assert(!bender_init());
    assert(bender_poll_v2_open(2, sizeof(h), &h));
    memset(&sentinel, 0xa5, sizeof(sentinel));
    r = sentinel;
    assert(!bender_poll_v2_open(1, sizeof(h), &h));
    assert(!bender_poll_v2_open(2, sizeof(h)-1, &h));
    bad = h; bad.version++;
    assert(bender_poll_v2_check(bad, 1, NULL, NULL, 3, &r) == BENDER_POLL_V2_ERROR);
    assert(!memcmp(&r, &sentinel, sizeof(r)));
    bad = h; bad.size--;
    assert(bender_poll_v2_check(bad, 1, NULL, NULL, 3, &r) == BENDER_POLL_V2_ERROR);
    assert(!memcmp(&r, &sentinel, sizeof(r)));
    for (n = 1; n <= 200; n = n == 1 ? 2 : 200) {
        int a = n, b = n;
        for (i = 0; i < 10000; i++) {
            int cond, v1, v2;
            rng = rng * 1664525u + 1013904223u;
            cond = (rng >> 30) != 0;
            if ((rng & 127) == 0) a = b = n;
            bender_vm.quantum = 1; bender_vm.quantum_remaining = a;
            v1 = bender_native_poll(cond); a = bender_vm.quantum_remaining;
            bender_vm.quantum_remaining = b;
            v2 = bender_poll_v2_check(h, cond, NULL, NULL, (uint32_t)i, &r);
            b = bender_vm.quantum_remaining;
            assert(a == b && v1 == (v2 == BENDER_POLL_V2_EXIT));
            assert(r.version == 2 && r.size == sizeof(r) && r.pc == (uint32_t)i);
            assert(r.token.version == 2 && r.token.size == sizeof(r.token));
            assert(r.token.generation == h.generation && r.token.cause == r.cause);
            if (v1) a = b = n;
        }
        if (n == 200) break;
    }
    bender_interpreter_interrupt(NULL);
    bender_vm.quantum_remaining = 17;
#ifdef BENDER_NO_INTERPRETER_INTERRUPT
    assert(bender_poll_v2_check(h, 1, NULL, NULL, 0, &r) == BENDER_POLL_V2_CONTINUE);
    assert(bender_vm.quantum_remaining == 17 && r.cause == BENDER_POLL_V2_CAUSE_NONE);
#else
    assert(bender_poll_v2_check(h, 1, NULL, NULL, 0, &r) == BENDER_POLL_V2_EXIT);
    assert(bender_vm.quantum_remaining == 17 && r.cause == BENDER_POLL_V2_CAUSE_LEGACY_INTERRUPT);
#endif
    bender_interpreter_interrupt_handled(NULL);
    saved = bender_vm_alloc(); bender_vm_save(saved); old = h;
    bender_vm_load(saved); bender_vm_free(saved);
    r = sentinel;
    assert(bender_poll_v2_check(old, 1, NULL, NULL, 0, &r) == BENDER_POLL_V2_STALE);
    assert(!memcmp(&r, &sentinel, sizeof(r)));
    assert(bender_poll_v2_open(2, sizeof(h), &h));
    previous = h.generation;
    for (i = 0; i < 1000; i++) {
        old = h;
        saved = bender_vm_alloc(); bender_vm_save(saved);
        bender_vm_load(saved); bender_vm_free(saved);
        assert(bender_poll_v2_check(old, 1, NULL, NULL, 0, &r) == BENDER_POLL_V2_STALE);
        assert(bender_poll_v2_open(2, sizeof(h), &h));
        assert(h.generation > previous); previous = h.generation;
    }
    bender_deinit();
    assert(!bender_poll_v2_open(2, sizeof(h), &h));
    assert(bender_poll_v2_check(h, 1, NULL, NULL, 0, &r) == BENDER_POLL_V2_STALE);
    for (i = 0; i < 1000; i++) {
        assert(!bender_init());
        assert(bender_poll_v2_check(old, 1, NULL, NULL, 0, &r) == BENDER_POLL_V2_STALE);
        assert(bender_poll_v2_open(2, sizeof(h), &h));
        assert(h.generation > previous); previous = h.generation;
        assert(bender_poll_v2_check(old, 1, NULL, NULL, 0, &r) == BENDER_POLL_V2_STALE);
        old = h;
        bender_deinit();
    }
#ifndef _WIN32
    concurrent_test();
#endif
    return 0;
#endif
}

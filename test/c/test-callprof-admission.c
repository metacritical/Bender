/* AI-authored: focused tests of the experimental admission scaffold. */
#include "callprof.h"
#ifdef CALLPROF_RUNTIME_TEST
#include <bender.h>
#endif
#include <assert.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static const uint32_t reasons[] = {
    CALLPROF_SECOND_VM, CALLPROF_THREADED_CALL, CALLPROF_THREAD_WORKER,
    CALLPROF_THREAD_POOL, CALLPROF_TIMEOUT_THREAD, CALLPROF_LANE_START,
    CALLPROF_VM_LOAD, CALLPROF_FORK_CHILD, CALLPROF_UNKNOWN,
    CALLPROF_SCOPE_UNSEALED, CALLPROF_ACTIVE_C_ENTRY, CALLPROF_ACTIVE_FIBER_ENTRY, CALLPROF_ACTIVE_DYNAMIC_COMPILE, CALLPROF_KEYWORD_RESOLUTION, CALLPROF_GC_BOUNDARY, CALLPROF_FINALIZER_CALLBACK, CALLPROF_FIBER_MARSHAL, CALLPROF_FRAMED_UNMARSHAL, CALLPROF_ABSTRACT_MARSHAL, CALLPROF_NATIVE_EXECUTOR, CALLPROF_NATIVE_CONTINUATION, CALLPROF_ALIAS_FAST_PATH, CALLPROF_EPOCH_EXHAUSTED, CALLPROF_MUTATION_BOUNDARY, CALLPROF_UNSAFE_FRAME_PREFLIGHT, CALLPROF_INVALID_PC, CALLPROF_IDENTITY_LOSS, CALLPROF_EDGE_LOSS
};
static void incomplete(void) {
    assert(!callprof_complete());
    assert(!strcmp(callprof_incomplete_reason(), "implementation_not_validated"));
}
static void *race(void *arg) {
    uintptr_t n = (uintptr_t)arg;
    for (int i = 0; i < 10000; ++i) {
        callprof_admit_vm();
        callprof_note_unsupported(reasons[n % (sizeof(reasons) / sizeof(reasons[0]))]);
    }
    return NULL;
}
#ifndef CALLPROF_RUNTIME_TEST
/* Force concurrent notes after the phase CAS, before begin's reason recheck. */
static pthread_mutex_t begin_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t begin_cond = PTHREAD_COND_INITIALIZER;
static int begin_release, begin_done;
static void *begin_note_worker(void *arg) {
    (void)arg;
    assert(!pthread_mutex_lock(&begin_mutex));
    while (!begin_release) assert(!pthread_cond_wait(&begin_cond, &begin_mutex));
    assert(!pthread_mutex_unlock(&begin_mutex));
    for (int i = 0; i < 1000; ++i) callprof_note_unsupported(CALLPROF_GC_BOUNDARY);
    assert(!pthread_mutex_lock(&begin_mutex));
    ++begin_done;
    assert(!pthread_cond_broadcast(&begin_cond));
    assert(!pthread_mutex_unlock(&begin_mutex));
    return NULL;
}
static void begin_race_hook(void) {
    assert(!pthread_mutex_lock(&begin_mutex));
    begin_release = 1;
    assert(!pthread_cond_broadcast(&begin_cond));
    while (begin_done != 4) assert(!pthread_cond_wait(&begin_cond, &begin_mutex));
    assert(!pthread_mutex_unlock(&begin_mutex));
}
static void begin_race_test(void) {
    pthread_t workers[4];
    callprof_admit_vm();
    callprof_test_set_begin_hook(begin_race_hook);
    for (int i = 0; i < 4; ++i) assert(!pthread_create(&workers[i], NULL, begin_note_worker, NULL));
    assert(!callprof_begin_sealed(CALLPROF_SEALED_TOKEN_V1));
    for (int i = 0; i < 4; ++i) assert(!pthread_join(workers[i], NULL));
    callprof_test_set_begin_hook(NULL);
    assert(callprof_test_phase() == CALLPROF_STOPPED);
    assert((callprof_reasons() & (CALLPROF_GC_BOUNDARY | CALLPROF_SCOPE_UNSEALED)) ==
           (CALLPROF_GC_BOUNDARY | CALLPROF_SCOPE_UNSEALED));
    /* There is no recording flag or hook in this scaffold. */
    incomplete();
}
#endif
#ifdef CALLPROF_RUNTIME_TEST
static void runtime_vm(void) {
    assert(!bender_init());
    assert(callprof_vm_count() == 1 && !callprof_reasons());
    BenderTable *env = bender_core_env(NULL);
    Bender result;
    assert(!bender_dostring(env, "(os/posix-fork)", "callprof-fork", &result));
    if (bender_checktype(result, BENDER_NIL)) {
        _exit((callprof_reasons() & CALLPROF_FORK_CHILD) && !callprof_complete() ? 0 : 1);
    }
    int fork_status;
    assert(wait(&fork_status) > 0 && WIFEXITED(fork_status) && WEXITSTATUS(fork_status) == 0);
    assert(!(callprof_reasons() & CALLPROF_FORK_CHILD));
    assert(!bender_dostring(env, "(thread/join (thread/new (fn [] 1)))", "callprof-thread", &result));
    assert(callprof_reasons() & CALLPROF_THREAD_WORKER);
    BenderVM *saved = bender_vm_alloc();
    bender_vm_save(saved);
    assert(!(callprof_reasons() & CALLPROF_VM_LOAD));
    bender_vm_load(saved);
    assert(callprof_reasons() & CALLPROF_VM_LOAD);
    bender_vm_free(saved);
    bender_deinit();
    assert(!bender_init());
    assert(callprof_vm_count() == 2);
    assert(callprof_reasons() & CALLPROF_SECOND_VM);
    incomplete();
    bender_deinit();
}
#endif
int main(int argc, char **argv) {
#ifdef CALLPROF_RUNTIME_TEST
    (void)argc; (void)argv;
    runtime_vm();
    puts("callprof runtime admission: ok");
    return 0;
#else
    if (argc > 1 && !strcmp(argv[1], "begin-race")) {
        begin_race_test();
        puts("callprof begin race: ok");
        return 0;
    }
    pid_t race_child = fork();
    assert(race_child >= 0);
    if (!race_child) { begin_race_test(); _exit(0); }
    int race_status;
    assert(waitpid(race_child, &race_status, 0) == race_child && WIFEXITED(race_status) && WEXITSTATUS(race_status) == 0);
    pthread_t threads[28];
    assert(CALLPROF_KNOWN_MASK == UINT32_C(0x0fffffff));
    for (unsigned i = 0; i < 28; ++i) {
        assert(reasons[i] == (UINT32_C(1) << i));
        pid_t p = fork();
        assert(p >= 0);
        if (!p) {
            callprof_note_unsupported(reasons[i]);
            assert(callprof_reasons() == reasons[i]);
            callprof_note_unsupported(reasons[i] | UINT32_C(0xf0000000));
            assert(callprof_reasons() == (reasons[i] | CALLPROF_UNKNOWN));
            _exit(0);
        }
        int st;
        assert(waitpid(p, &st, 0) == p && WIFEXITED(st) && WEXITSTATUS(st) == 0);
    }
    pid_t p = fork();
    assert(p >= 0);
    if (!p) { callprof_note_unsupported(0); assert(callprof_reasons() == CALLPROF_UNKNOWN); _exit(0); }
    int st;
    assert(waitpid(p, &st, 0) == p && WIFEXITED(st) && WEXITSTATUS(st) == 0);
    for (int mode = 0; mode < 3; ++mode) {
        pid_t q = fork();
        assert(q >= 0);
        if (!q) {
            if (mode != 0) callprof_admit_vm();
            if (mode == 2) callprof_note_unsupported(CALLPROF_GC_BOUNDARY);
            assert(!callprof_begin_sealed(mode == 1 ? 0 : CALLPROF_SEALED_TOKEN_V1));
            assert(callprof_test_phase() == CALLPROF_STOPPED);
            assert(callprof_reasons() & CALLPROF_SCOPE_UNSEALED);
            assert(!callprof_begin_sealed(CALLPROF_SEALED_TOKEN_V1));
            incomplete();
            _exit(0);
        }
        int qs;
        assert(waitpid(q, &qs, 0) == q && WIFEXITED(qs) && WEXITSTATUS(qs) == 0);
    }
    assert(callprof_test_phase() == CALLPROF_PRE_ADMISSION);
    incomplete();
    assert(callprof_vm_count() == 0 && callprof_reasons() == 0);
    callprof_admit_vm();
    assert(callprof_vm_count() == 1 && callprof_reasons() == 0);
    incomplete();
    pid_t phase_child = fork();
    assert(phase_child >= 0);
    if (!phase_child) {
        assert(callprof_begin_sealed(CALLPROF_SEALED_TOKEN_V1));
        assert(callprof_test_phase() == CALLPROF_ACTIVE);
        assert(!callprof_begin_sealed(CALLPROF_SEALED_TOKEN_V1));
        assert(callprof_test_phase() == CALLPROF_STOPPED);
        assert(callprof_reasons() == CALLPROF_SCOPE_UNSEALED);
        incomplete();
        _exit(0);
    }
    int phase_status;
    assert(waitpid(phase_child, &phase_status, 0) == phase_child && WIFEXITED(phase_status) && WEXITSTATUS(phase_status) == 0);
    pid_t child = fork();
    assert(child >= 0);
    if (!child) {
        callprof_note_unsupported(CALLPROF_FORK_CHILD);
        assert(callprof_reasons() == CALLPROF_FORK_CHILD);
        incomplete();
        _exit(0);
    }
    int status;
    assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    assert(callprof_reasons() == 0);
    for (uintptr_t i = 0; i < 28; ++i) assert(!pthread_create(&threads[i], NULL, race, (void *)i));
    for (int i = 0; i < 28; ++i) assert(!pthread_join(threads[i], NULL));
    assert(callprof_vm_count() == 2);
    assert(callprof_reasons() == CALLPROF_KNOWN_MASK);
    callprof_note_unsupported(0x80000000u);
    assert(callprof_vm_count() == 2);
    assert(callprof_reasons() == CALLPROF_KNOWN_MASK);
    incomplete();
    puts("callprof admission scaffold: ok");
    return 0;
#endif
}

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
    CALLPROF_VM_LOAD, CALLPROF_FORK_CHILD, CALLPROF_UNKNOWN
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
int main(void) {
#ifdef CALLPROF_RUNTIME_TEST
    runtime_vm();
    puts("callprof runtime admission: ok");
    return 0;
#else
    pthread_t threads[9];
    incomplete();
    assert(callprof_vm_count() == 0 && callprof_reasons() == 0);
    callprof_admit_vm();
    assert(callprof_vm_count() == 1 && callprof_reasons() == 0);
    incomplete();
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
    for (uintptr_t i = 0; i < 9; ++i) assert(!pthread_create(&threads[i], NULL, race, (void *)i));
    for (int i = 0; i < 9; ++i) assert(!pthread_join(threads[i], NULL));
    assert(callprof_vm_count() == 2);
    assert(callprof_reasons() == ((CALLPROF_UNKNOWN << 1) - 1));
    callprof_note_unsupported(0x80000000u);
    assert(callprof_vm_count() == 2);
    assert(callprof_reasons() == ((CALLPROF_UNKNOWN << 1) - 1));
    incomplete();
    puts("callprof admission scaffold: ok");
    return 0;
#endif
}

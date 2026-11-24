/* AI-authored: integration and mutation-sensitive admission tests. */
#include "callprof.h"
#include <bender.h>
#include <assert.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static const struct route { const char *name; const char *source; uint32_t bit; } routes[] = {
    {"generic", "(ev/thread (fn [] 1) nil :n)", CALLPROF_THREADED_CALL},
    {"worker", "(thread/join (thread/new (fn [] 1)))", CALLPROF_THREAD_WORKER},
    {"pool", "(def p (pool/spawn 1)) (pool/stop p)", CALLPROF_THREAD_POOL},
    {"timeout", "(ev/deadline 100 nil (fiber/current) true)", CALLPROF_TIMEOUT_THREAD},
    {"lane", "(proc/lanes-start 1) (proc/lanes-stop)", CALLPROF_LANE_START}
};
static void fresh(const struct route *r, int fail) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    if (fail) callprof_test_fail_create(r->bit);
    Bender out;
    int status = bender_dostring(env, r->source, "callprof-route", &out);
    assert(callprof_test_creates() & r->bit);
    assert(!(callprof_test_order_failures() & r->bit));
    assert(callprof_reasons() & r->bit);
    assert(!callprof_complete());
    if (fail) assert(status != 0);
    else assert(status == 0);
    /* Immediate process exit keeps detached timeout/generic worker isolated. */
}
static void run(const struct route *r, int fail) {
    pid_t pid = fork();
    assert(pid >= 0);
    if (!pid) { fresh(r, fail); _exit(0); }
    int status;
    assert(waitpid(pid, &status, 0) == pid);
    if (!WIFEXITED(status) || WEXITSTATUS(status)) {
        fprintf(stderr, "FAILED route %s fail=%d status=%d\n", r->name, fail, status);
        exit(1);
    }
    printf("PASS route %s fail=%d\n", r->name, fail);
}
static void *init_thread(void *unused) {
    (void)unused;
    assert(!bender_init());
    bender_deinit();
    return NULL;
}
static int nested_calls;
static void nested_note(void) {
    nested_calls++;
    callprof_note_unsupported(CALLPROF_THREAD_POOL);
}
static void reentrant(void) {
    callprof_test_set_reentry_hook(nested_note);
    callprof_note_unsupported(CALLPROF_VM_LOAD);
    callprof_test_set_reentry_hook(NULL);
    assert(nested_calls == 1);
    assert(callprof_reasons() == (CALLPROF_VM_LOAD | CALLPROF_THREAD_POOL));
    assert(!callprof_complete());
    callprof_note_unsupported(CALLPROF_VM_LOAD);
    assert(callprof_reasons() == (CALLPROF_VM_LOAD | CALLPROF_THREAD_POOL));
}
static volatile sig_atomic_t signal_seen;
static void signal_note(int sig) {
    (void)sig;
    callprof_note_unsupported(CALLPROF_TIMEOUT_THREAD);
    signal_seen = 1;
}
static void *send_signal(void *target) {
    pthread_t *thread = target;
    assert(!pthread_kill(*thread, SIGUSR1));
    return NULL;
}
static void signal_test(void) {
    assert(signal(SIGUSR1, signal_note) != SIG_ERR);
    pthread_t target = pthread_self(), sender;
    assert(!pthread_create(&sender, NULL, send_signal, &target));
    while (!signal_seen) callprof_note_unsupported(CALLPROF_VM_LOAD);
    assert(!pthread_join(sender, NULL));
    callprof_note_unsupported(CALLPROF_VM_LOAD);
    assert(signal_seen);
    assert(callprof_reasons() == (CALLPROF_TIMEOUT_THREAD | CALLPROF_VM_LOAD));
    assert(!callprof_complete());
}
static void preinit(void) {
    callprof_note_unsupported(CALLPROF_VM_LOAD);
    callprof_note_unsupported(CALLPROF_VM_LOAD);
    assert(callprof_reasons() == CALLPROF_VM_LOAD);
    assert(!bender_init());
    assert(callprof_vm_count() == 1 && callprof_reasons() == CALLPROF_VM_LOAD);
    bender_deinit();
}
static void saturation(void) {
    callprof_test_reset_count(1);
    callprof_admit_vm();
    assert(callprof_vm_count() == 2 && (callprof_reasons() & CALLPROF_SECOND_VM));
    for (int i=0;i<10000;i++) callprof_admit_vm();
    assert(callprof_vm_count() == 2 && !callprof_complete());
}
static void concurrent(void) {
    pthread_t threads[8];
    for (int i=0;i<8;i++) assert(!pthread_create(&threads[i],NULL,init_thread,NULL));
    for (int i=0;i<8;i++) assert(!pthread_join(threads[i],NULL));
    assert(callprof_vm_count() == 2 && (callprof_reasons() & CALLPROF_SECOND_VM));
    assert(!callprof_complete());
}
int main(void) {
    for (size_t i=0;i<sizeof(routes)/sizeof(routes[0]);i++) {
        run(&routes[i], 0); run(&routes[i], 1);
    }
    pid_t pid = fork(); assert(pid >= 0);
    if (!pid) { concurrent(); _exit(0); }
    int status; assert(waitpid(pid,&status,0)==pid && WIFEXITED(status) && !WEXITSTATUS(status));
    puts("PASS concurrent VM init");
    pid = fork(); assert(pid >= 0);
    if (!pid) { preinit(); _exit(0); }
    assert(waitpid(pid,&status,0)==pid && WIFEXITED(status) && !WEXITSTATUS(status));
    puts("PASS note before init and repeated notes");
    pid = fork(); assert(pid >= 0);
    if (!pid) { saturation(); _exit(0); }
    assert(waitpid(pid,&status,0)==pid && WIFEXITED(status) && !WEXITSTATUS(status));
    puts("PASS injected near-saturation");
    pid = fork(); assert(pid >= 0);
    if (!pid) { reentrant(); _exit(0); }
    assert(waitpid(pid,&status,0)==pid && WIFEXITED(status) && !WEXITSTATUS(status));
    puts("PASS nested note");
    pid = fork(); assert(pid >= 0);
    if (!pid) { signal_test(); _exit(0); }
    assert(waitpid(pid,&status,0)==pid && WIFEXITED(status) && !WEXITSTATUS(status));
    puts("PASS signal-handler note");
    return 0;
}

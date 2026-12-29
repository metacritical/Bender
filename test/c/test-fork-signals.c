/* AI-authored regression based on the independent reviewer's signal probe. */
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#include <stdio.h>
static int calls;
static void callback(BenderEVGenericMessage m) { (void)m; calls++; }
static void handler(int s) {
    BenderEVGenericMessage m = {0};
    (void)s;
    bender_ev_post_event(NULL, callback, m);
}
static int check(int pending, int prepare) {
    calls = 0;
    if (pending) raise(SIGUSR1);
    sigset_t all, old;
    sigfillset(&all);
    if (sigprocmask(SIG_BLOCK, &all, &old)) return 1;
    if (prepare) bender_ev_fork_prepare();
    pid_t p = fork();
    if (!p) {
        alarm(2);
        bender_ev_fork_child();
        sigprocmask(SIG_SETMASK, &old, NULL);
        if (!pending) raise(SIGUSR1);
        bender_loop();
        int fail = calls != 1 || bender_vm.listener_count != 0 || !bender_loop_done();
        bender_deinit();
        _exit(fail);
    }
    sigprocmask(SIG_SETMASK, &old, NULL);
    int status;
    if (p < 0 || waitpid(p, &status, 0) != p || !WIFEXITED(status) || WEXITSTATUS(status)) return 1;
    if (prepare || !pending) {
        if (!pending) raise(SIGUSR1);
        bender_loop();
        if (calls != 1 || bender_vm.listener_count) return 1;
    } else {
        /* Direct child-only repair consumes the shared pipe; restore parent
         * bookkeeping for this low-level reproducer before teardown. */
        bender_vm.listener_count = 0;
    }
    return 0;
}
int main(void) {
    alarm(10);
    bender_init();
    signal(SIGUSR1, handler);
    int fail = check(1, 0) || check(1, 1) || check(0, 1);
    bender_deinit();
    puts(fail ? "fork signal regression FAILED" : "fork signal regression passed");
    return fail;
}

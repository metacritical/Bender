/* AI-authored regression based on the independent reviewer's signal probe. */
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "util.h"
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
static int check_parent_only(void) {
    calls = 0;
    int gate[2];
    if (pipe(gate)) return 1;
    sigset_t all, old;
    sigfillset(&all);
    if (sigprocmask(SIG_BLOCK, &all, &old)) {
        close(gate[0]);
        close(gate[1]);
        return 1;
    }
    bender_ev_fork_prepare();
    pid_t p = fork();
    if (!p) {
        close(gate[1]);
        char unused;
        /* EOF releases the child only after the parent posts SIGUSR1. */
        if (read(gate[0], &unused, 1) != 0) _exit(1);
        close(gate[0]);
        bender_ev_fork_child(1);
        if (sigprocmask(SIG_SETMASK, &old, NULL)) _exit(1);
        /* Sample even if a wrongly inherited callback has no listener charge. */
        bender_loop1_poll_now();
        int fail = calls || bender_vm.listener_count || bender_vm.quantum_posts ||
                   !bender_loop_done();
        bender_deinit();
        _exit(fail);
    }
    close(gate[0]);
    int fail = sigprocmask(SIG_SETMASK, &old, NULL) || p < 0 || raise(SIGUSR1);
    close(gate[1]);
    int status;
    if (p < 0 || waitpid(p, &status, 0) != p || !WIFEXITED(status) || WEXITSTATUS(status))
        return 1;
    bender_loop1_poll_now();
    return fail || calls != 1 || bender_vm.listener_count || bender_vm.quantum_posts ||
           !bender_loop_done();
}
/* Leave exactly one callback after sixteen full 4096-event drain batches.
 * With pipe wakes this also crosses the 1 MiB Linux pipe into overflow.
 * Both copies must finish without a subsequent post waking the last node. */
enum { BURST = 16 * 4096 + 1 };
static void ordered(BenderEVGenericMessage m) {
    if (m.argi != calls++) _exit(2);
}
static int drain_burst(void) {
    bender_loop();
    return calls != BURST || bender_vm.listener_count || bender_vm.quantum_posts ||
           !bender_loop_done();
}
static int check_burst(void) {
    BenderEVGenericMessage m = {0};
    calls = 0;
    for (int i = 0; i < BURST; i++) {
        m.argi = i;
        bender_ev_post_internal(NULL, ordered, m);
    }
    sigset_t all, old;
    sigfillset(&all);
    if (sigprocmask(SIG_BLOCK, &all, &old)) return 1;
    bender_ev_fork_prepare();
    pid_t p = fork();
    if (!p) {
        alarm(5);
        bender_ev_fork_child(1);
        sigprocmask(SIG_SETMASK, &old, NULL);
        int fail = drain_burst();
        bender_deinit();
        _exit(fail);
    }
    sigprocmask(SIG_SETMASK, &old, NULL);
    int status;
    return p < 0 || waitpid(p, &status, 0) != p || !WIFEXITED(status) ||
           WEXITSTATUS(status) || drain_burst();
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
        bender_ev_fork_child(prepare);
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
    int fail = check_parent_only() || check_burst() || check(1, 0) || check(1, 1) || check(0, 1);
    bender_deinit();
    puts(fail ? "fork signal regression FAILED" : "fork signal regression passed");
    return fail;
}

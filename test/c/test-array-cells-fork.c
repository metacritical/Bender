/* AI-authored concurrent page churn/fork regression. */
#include <assert.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>
#include <bender.h>
static int done;
static void *churn(void *unused) {
    (void)unused;
    assert(!bender_init());
    while (!__atomic_load_n(&done, __ATOMIC_ACQUIRE)) {
        BenderArray *a = bender_array(2);
        bender_array_push(a, bender_wrap_integer(42));
        bender_collect();
    }
    bender_deinit();
    return NULL;
}
int main(void) {
    setenv("BENDER_ARRAY_CELLS", "1", 1);
    assert(!bender_init());
    BenderArray *warm = bender_array(1);
    bender_gcroot(bender_wrap_array(warm));
    /* Resolve the supported language API before other threads start. */
    BenderTable *env = bender_core_env(NULL);
    Bender entry;
    bender_resolve(env, bender_csymbol("os/posix-fork"), &entry);
    BenderCFunction fork_api = bender_unwrap_cfunction(entry);
    pthread_t thread;
    assert(!pthread_create(&thread, NULL, churn, NULL));
    for (int i = 0; i < 300; i++) {
        Bender child = fork_api(0, NULL);
        if (bender_checktype(child, BENDER_NIL)) {
            alarm(5);
            BenderArray *a = bender_array(2);
            bender_array_push(a, bender_wrap_integer(7));
            bender_collect();
            _exit(0);
        }
        int status;
        assert(waitpid(-1, &status, 0) > 0);
        assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    }
    __atomic_store_n(&done, 1, __ATOMIC_RELEASE);
    assert(!pthread_join(thread, NULL));
    bender_gcunroot(bender_wrap_array(warm));
    bender_deinit();
    return 0;
}

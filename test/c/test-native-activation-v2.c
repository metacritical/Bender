/* AI-authored synthetic runtime driver linked to the real amalgamated engine. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#include <pthread.h>
#include "../../src/core/bender-features.h"
#include "../../src/core/state.h"
#include "../../src/core/native_activation_v2.h"
static BenderFuncDef definition;
static BenderNativeObservationV2 observation(void) {
    BenderNativeObservationV2 o;
    memset(&o, 0, sizeof(o));
    o.definition = &definition; o.vm = bender_native_activation_v2_vm(); o.owner = 2; o.generation = 3;
    o.stack = 4; o.frame = 5; o.descriptor = 6; o.epoch = 7;
    return o;
}
static void *fresh_vm(void *p) {
    bender_init();
    *(uint64_t *)p = bender_native_activation_v2_vm();
    bender_deinit();
    return NULL;
}
static void *foreign(void *a) {
    bender_native_activation_v2_unpark(a);
    return NULL;
}
static void scenario(int mode) {
    BenderNativeActivationV2 a = {0}, child = {0};
    BenderNativeInvocationV2 i, j;
    BenderNativeObservationV2 o = observation(), t = o;
    BenderNativeExitV2 e;
    BenderNativeTokenV2 token;
    BenderNativeCookieV2 cookie;
    BenderVM snapshot = {0};
    bender_native_activation_v2_test_exhaust(0);
    assert(bender_native_activation_v2_begin(&a, &i, &o));
    assert(bender_native_activation_v2_authority(&i));
    o.pc = 1;
    bender_native_activation_v2_publish(&i, &o);
    if (mode == 63) { bender_native_activation_v2_await(); _exit(0); }
    if (mode == 64) {
        bender_vm.gc_active = 1;
        bender_vm.gc_signal_boundary = bender_vm.signal_buf;
        bender_panic("gc crossing");
    }
    if (mode == 61) { bender_deinit(); _exit(0); }
    if (mode >= 50) {
        uint64_t old = a.invocation;
        cookie = bender_native_activation_v2_suspend(&i, &o);
        if (mode == 60) {
            pthread_t thread;
            bender_native_activation_v2_park();
            assert(!pthread_create(&thread, NULL, foreign, &a));
            assert(!pthread_join(thread, NULL));
            _exit(0);
        }
        if (mode == 62) { bender_native_activation_v2_park(); bender_deinit(); _exit(0); }
        if (mode == 51) cookie.serial++;
        if (mode == 52) bender_native_activation_v2_abandon(&a);
        if (mode == 53 || mode == 54) bender_native_activation_v2_park();
        if (mode == 53 || mode == 55) { bender_vm_save(&snapshot); _exit(0); }
        if (mode == 54 || mode == 56) { bender_vm_load(&snapshot); _exit(0); }
        if (mode == 57) assert(bender_native_activation_v2_begin(&child, &j, &o));
        if (mode == 58) { bender_native_activation_v2_park(); bender_native_activation_v2_unpark(&a); }
        assert(bender_native_activation_v2_resume(cookie, &i, &o));
        assert(a.invocation && a.invocation != old);
        if (mode == 59) bender_native_activation_v2_resume(cookie, &i, &o);
        bender_native_activation_v2_emit(&i, 0, &o, NULL, &e);
    } else if (mode == 20 || mode == 21) {
        uint64_t saved = a.invocation;
        cookie = bender_native_activation_v2_suspend(&i, &o);
        bender_native_activation_v2_test_exhaust(1);
        assert(!bender_native_activation_v2_resume(cookie, &i, &o));
        assert(!bender_native_activation_v2_authority(&i));
        assert(a.phase == NV2_DEOPT_ONLY && a.last_invocation == saved);
        if (mode == 21) bender_native_activation_v2_pending(&i, &o, &token);
        bender_native_activation_v2_emit(&i, 0, &o, NULL, &e);
        assert(e.invocation_id == saved && e.generation == o.generation);
    } else if (mode >= 30 && mode <= 32) {
        t.frame = 8; t.pc = 0; t.descriptor = mode == 32 ? 0 : 9;
        bender_native_activation_v2_frame(&i, &o, &t);
        bender_native_activation_v2_emit(&i, 1, &t, NULL, &e);
        assert(e.invocation_id == a.invocation && e.frame_serial == t.frame);
        if (mode == 31) e.frame_serial = o.frame;
        o = t;
    } else if (mode == 43) {
        cookie = bender_native_activation_v2_suspend(&i, &o);
        assert(bender_native_activation_v2_begin(&child, &j, &o));
        (void)bender_native_activation_v2_suspend(&j, &o);
        assert(bender_native_activation_v2_begin(&child, &i, &o));
    } else if (mode == 42 || mode == 47) {
        /* Exact reviewer repro, plus an alias that only the chain check catches. */
        cookie = bender_native_activation_v2_suspend(&i, &o);
        if (mode == 47) { a.phase = NV2_RETIRED; a.running = 0; }
        assert(bender_native_activation_v2_begin(&a, &j, &o));
        bender_native_activation_v2_emit(&j, 0, &o, NULL, &e);
        bender_native_activation_v2_finish(&a, 0, &o, &e);
        assert(bender_vm.native_v2_activations == &a && !a.running);
    } else if (mode == 44) {
        cookie = bender_native_activation_v2_suspend(&i, &o);
        assert(bender_native_activation_v2_begin(&child, &j, &o));
        (void)bender_native_activation_v2_suspend(&j, &o);
        assert(bender_native_activation_v2_begin(&a, &i, &o));
    } else if (mode == 45 || mode == 46) {
        /* Simulate a detached record that has not been retired. */
        (void)bender_native_activation_v2_suspend(&i, &o);
        bender_native_activation_v2_park();
        if (mode == 45) a.phase = NV2_RETIRED;
        else a.running = 0;
        assert(bender_native_activation_v2_begin(&a, &j, &o));
    } else if (mode == 40) {
        cookie = bender_native_activation_v2_suspend(&i, &o);
        assert(bender_native_activation_v2_begin(&child, &j, &o));
        assert(!bender_native_activation_v2_authority(&i)); /* fatal: not top */
    } else if (mode == 41) {
        cookie = bender_native_activation_v2_suspend(&i, &o);
        assert(bender_native_activation_v2_begin(&child, &j, &o));
        bender_native_activation_v2_emit(&j, 0, &o, NULL, &e);
        bender_native_activation_v2_finish(&child, 0, &o, &e);
        assert(bender_vm.native_v2_activations == &a && !bender_native_activation_v2_authority(&i));
        assert(bender_native_activation_v2_resume(cookie, &i, &o));
        bender_native_activation_v2_emit(&i, 3, &o, NULL, &e);
    } else {
        bender_native_activation_v2_pending(&i, &o, &token);
        if (mode >= 10 && mode <= 12)
            bender_native_activation_v2_emit(&i, mode == 10 ? 0 : mode == 11 ? 3 : 1, &o, NULL, &e);
        if (mode == 13) bender_native_activation_v2_pending(&i, &o, &token);
        if (mode == 14) token.activation_id++;
        if (mode == 22) token.generation--; /* invocation remains correct */
        if (mode == 19) bender_native_activation_v2_publish(&i, &o);
        bender_native_activation_v2_emit(&i, 2, &o, &token, &e);
        switch (mode) {
            case 1: e.invocation_id--; break;
            case 2: e.invocation_id++; break;
            case 3: e.generation++; break;
            case 4: e.abi++; break;
            case 5: e.pc++; break;
            case 6: e.descriptor_id++; break;
            case 7: e.token_sequence++; break;
            case 8: o.frame++; break;
            case 15: e.flags = 1; break;
            case 16: e.cause = 2; break;
            case 17: e.size--; break;
            case 18: e.reserved[1] = 1; break;
        }
    }
    bender_native_activation_v2_finish(&a, 0, &o, &e);
    assert(!bender_vm.native_v2_activations && a.phase == NV2_RETIRED && !a.pending.sequence);
    if (mode == 9) bender_native_activation_v2_finish(&a, 0, &o, &e);
    if (mode == 48) {
        assert(bender_native_activation_v2_begin(&a, &i, &o));
        bender_native_activation_v2_emit(&i, 0, &o, NULL, &e);
        bender_native_activation_v2_finish(&a, 0, &o, &e);
        assert(!bender_vm.native_v2_activations && a.phase == NV2_RETIRED);
    }
}
static void dies(int mode) {
    int fds[2], status; char text[256] = {0};
    assert(!pipe(fds));
    pid_t pid = fork(); assert(pid >= 0);
    if (!pid) {
        close(fds[0]); assert(dup2(fds[1], STDERR_FILENO) >= 0); close(fds[1]);
        scenario(mode); _exit(0);
    }
    close(fds[1]);
    size_t used = 0; ssize_t n;
    while (used < sizeof(text) - 1 && (n = read(fds[0], text + used, sizeof(text) - 1 - used)) > 0)
        used += (size_t)n;
    assert(used > 0);
    close(fds[0]); assert(waitpid(pid, &status, 0) == pid);
    assert(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
    assert(strstr(text, mode == 64 ? "collection callback must not raise" : "native v2 activation protocol failure"));
    if (mode == 42 || mode == 43 || mode == 44 || mode == 47)
        assert(strstr(text, "native v2 activation already in TLS chain"));
}
/* Real try/signal path, including callback-local catch and nested deaths. */
static void recovery_tests(void) {
    static BenderNativeActivationV2 a[3];
    BenderNativeInvocationV2 i[3];
    BenderNativeObservationV2 o = observation();
    BenderTryState outer, local;
    BenderNativeCookieV2 c;
    for (int depth = 1; depth <= 3; depth++) {
        memset(a, 0, sizeof(a));
        if (bender_try(&outer) == BENDER_SIGNAL_OK) {
            for (int n = 0; n < depth; n++) {
                assert(bender_native_activation_v2_begin(&a[n], &i[n], &o));
                if (n + 1 < depth) (void)bender_native_activation_v2_suspend(&i[n], &o);
            }
            bender_panic("injected cancellation/error");
        }
        bender_restore(&outer);
        for (int n = 0; n < depth; n++) assert(a[n].phase == NV2_ABANDONED);
        assert(!bender_vm.native_v2_activations);
    }
    memset(a, 0, sizeof(a));
    assert(bender_native_activation_v2_begin(&a[0], &i[0], &o));
    c = bender_native_activation_v2_suspend(&i[0], &o);
    if (bender_try(&local) == BENDER_SIGNAL_OK) {
        assert(bender_native_activation_v2_begin(&a[1], &i[1], &o));
        bender_panic("callback caught");
    }
    bender_restore(&local);
    assert(a[1].phase == NV2_ABANDONED && a[0].phase == NV2_SUSPENDED);
    bender_native_activation_v2_await();
    bender_native_activation_v2_switch(NULL, 0);
    assert(a[0].parked);
    bender_native_activation_v2_switch(NULL, 1);
    assert(!a[0].parked);
    assert(bender_native_activation_v2_resume(c, &i[0], &o));
    bender_native_activation_v2_abandon(&a[0]);
    {
        BenderFiber f;
        uint64_t before = bender_native_activation_v2_fiber_id(&f);
        memset(a, 0, sizeof(a));
        o.fiber = &f; o.owner = before;
        assert(bender_native_activation_v2_begin(&a[0], &i[0], &o));
        (void)bender_native_activation_v2_suspend(&i[0], &o);
        bender_native_activation_v2_switch(&f, 0);
        assert(a[0].parked);
        bender_native_activation_v2_switch(&f, 1);
        assert(!a[0].parked);
        bender_native_activation_v2_switch(&f, 0);
        bender_native_activation_v2_fiber_clear(&f);
        assert(a[0].phase == NV2_ABANDONED);
        assert(before != bender_native_activation_v2_fiber_id(&f));
        bender_native_activation_v2_fiber_clear(&f);
    }
}
/* AI-authored exit regression: nested C checkpoints and a switched-out fiber
 * are not native authority. Exercise both teardown entry points in children. */
static void exit_tests(void) {
    for (int mode = 0; mode < 10; mode++) {
        int status;
        pid_t pid = fork(); assert(pid >= 0);
        if (!pid) {
            BenderTryState outer, inner;
            BenderFiber f = {0};
            BenderNativeActivationV2 a = {0};
            BenderNativeInvocationV2 i;
            BenderNativeObservationV2 o = observation();
            assert(bender_try(&outer) == BENDER_SIGNAL_OK);
            assert(bender_try(&inner) == BENDER_SIGNAL_OK);
            bender_native_activation_v2_switch(&f, 0);
            assert(!bender_vm.native_v2_recovery);
            /* Explicit identity-only state must also be harmless. */
            (void)bender_native_activation_v2_fiber_id(&f);
            if (mode >= 2) {
                assert(bender_native_activation_v2_begin(&a, &i, &o));
                if (mode >= 6) {
                    BenderTryState retained;
                    assert(bender_try(&retained) == BENDER_SIGNAL_OK);
                    if (mode >= 8) {
                        (void)bender_native_activation_v2_suspend(&i, &o);
                        bender_native_activation_v2_switch(NULL, 0);
                    }
                    bender_native_activation_v2_abandon(&a);
                    if (mode & 1) bender_deinit_for_exit();
                    else bender_deinit();
                    _exit(0);
                }
                if (mode >= 4) {
                    (void)bender_native_activation_v2_suspend(&i, &o);
                    bender_native_activation_v2_switch(NULL, 0);
                }
            }
            if (mode & 1) bender_deinit_for_exit();
            else bender_deinit();
            _exit(0);
        }
        assert(waitpid(pid, &status, 0) == pid);
        if (mode < 2 || mode >= 6) assert(WIFEXITED(status) && !WEXITSTATUS(status));
        else assert(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
    }
}
int main(void) {
    uint64_t first, second;
    bender_init(); first = bender_native_activation_v2_vm(); bender_deinit();
    bender_init(); second = bender_native_activation_v2_vm();
    assert(first && second && first != second);
    {
        pthread_t threads[3]; uint64_t ids[3] = {0};
        for (int n = 0; n < 3; n++) assert(!pthread_create(&threads[n], NULL, fresh_vm, &ids[n]));
        for (int n = 0; n < 3; n++) assert(!pthread_join(threads[n], NULL));
        for (int n = 0; n < 3; n++) {
            assert(ids[n] && ids[n] != first && ids[n] != second);
            for (int m = 0; m < n; m++) assert(ids[n] != ids[m]);
        }
    }
    printf("VM identity first=%llu second=%llu\n", (unsigned long long)first, (unsigned long long)second);
    fflush(stdout);
    definition.bytecode_length = 2;
    exit_tests();
    recovery_tests();
    scenario(0); scenario(20); scenario(30); scenario(32); scenario(41); scenario(48);
    for (int i = 1; i <= 19; i++) dies(i);
    dies(21); dies(22); dies(31); dies(40);
    for (int i = 42; i <= 47; i++) dies(i);
    scenario(50); scenario(58);
    for (int i = 51; i <= 57; i++) dies(i);
    dies(59); dies(60); dies(61); dies(62); dies(63); dies(64);
    {
        BenderVM saved = {0};
        bender_vm_save(&saved);
        bender_vm_load(&saved);
        assert(!bender_vm.native_v2_activations);
    }
    puts("native v2 activation ledger passed");
    return 0;
}

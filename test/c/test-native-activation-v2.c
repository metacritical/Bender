/* AI-authored synthetic runtime driver. No public executor is invoked.
 * Include the engine to inject ID exhaustion without a production reset seam. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#include "../../src/core/features.h"
#include "../../src/core/state.h"
static uint64_t issued;
static uint64_t test_issue(void) { return issued == UINT64_MAX ? 0 : ++issued; }
#define bender_poll_v2_generation_issue test_issue
#include "../../src/core/native_activation_v2.c"
#undef bender_poll_v2_generation_issue
static BenderFuncDef definition;
static BenderNativeObservationV2 observation(void) {
    BenderNativeObservationV2 o;
    memset(&o, 0, sizeof(o));
    o.definition = &definition; o.vm = 1; o.owner = 2; o.generation = 3;
    o.stack = 4; o.frame = 5; o.descriptor = 6; o.epoch = 7;
    return o;
}
static void scenario(int mode) {
    BenderNativeActivationV2 a = {0}, child = {0};
    BenderNativeInvocationV2 i, j;
    BenderNativeObservationV2 o = observation(), t = o;
    BenderNativeExitV2 e;
    BenderNativeTokenV2 token;
    issued = 0; nv2_top = NULL;
    assert(bender_native_activation_v2_begin(&a, &i, &o));
    assert(bender_native_activation_v2_authority(&i));
    o.pc = 1;
    bender_native_activation_v2_publish(&i, &o);
    if (mode == 20 || mode == 21) {
        uint64_t saved = a.invocation;
        a.phase = NV2_SUSPENDED; a.invocation = 0;
        issued = UINT64_MAX;
        assert(!bender_native_activation_v2_rekey(&i, &o));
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
        a.phase = NV2_SUSPENDED;
        assert(bender_native_activation_v2_begin(&child, &j, &o));
        child.phase = NV2_SUSPENDED;
        assert(bender_native_activation_v2_begin(&child, &i, &o));
    } else if (mode == 42 || mode == 47) {
        /* Exact reviewer repro, plus an alias that only the chain check catches. */
        a.phase = NV2_SUSPENDED;
        if (mode == 47) { a.phase = NV2_RETIRED; a.running = 0; }
        assert(bender_native_activation_v2_begin(&a, &j, &o));
        bender_native_activation_v2_emit(&j, 0, &o, NULL, &e);
        bender_native_activation_v2_finish(&a, 0, &o, &e);
        assert(nv2_top == &a && !a.running);
    } else if (mode == 44) {
        a.phase = NV2_SUSPENDED;
        assert(bender_native_activation_v2_begin(&child, &j, &o));
        child.phase = NV2_SUSPENDED;
        assert(bender_native_activation_v2_begin(&a, &i, &o));
    } else if (mode == 45 || mode == 46) {
        /* Simulate a detached record that has not been retired. */
        nv2_top = NULL;
        if (mode == 45) a.phase = NV2_RETIRED;
        else a.running = 0;
        assert(bender_native_activation_v2_begin(&a, &j, &o));
    } else if (mode == 40) {
        a.phase = NV2_SUSPENDED;
        assert(bender_native_activation_v2_begin(&child, &j, &o));
        assert(!bender_native_activation_v2_authority(&i)); /* fatal: not top */
    } else if (mode == 41) {
        a.phase = NV2_SUSPENDED;
        assert(bender_native_activation_v2_begin(&child, &j, &o));
        bender_native_activation_v2_emit(&j, 0, &o, NULL, &e);
        bender_native_activation_v2_finish(&child, 0, &o, &e);
        assert(nv2_top == &a && !bender_native_activation_v2_authority(&i));
        assert(bender_native_activation_v2_rekey(&i, &o));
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
    assert(!nv2_top && a.phase == NV2_RETIRED && !a.pending.sequence);
    if (mode == 9) bender_native_activation_v2_finish(&a, 0, &o, &e);
    if (mode == 48) {
        assert(bender_native_activation_v2_begin(&a, &i, &o));
        bender_native_activation_v2_emit(&i, 0, &o, NULL, &e);
        bender_native_activation_v2_finish(&a, 0, &o, &e);
        assert(!nv2_top && a.phase == NV2_RETIRED);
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
    assert(strstr(text, "native v2 activation protocol failure"));
    if (mode == 42 || mode == 43 || mode == 44 || mode == 47)
        assert(strstr(text, "native v2 activation already in TLS chain"));
}
int main(void) {
    definition.bytecode_length = 2;
    scenario(0); scenario(20); scenario(30); scenario(32); scenario(41); scenario(48);
    for (int i = 1; i <= 19; i++) dies(i);
    dies(21); dies(22); dies(31); dies(40);
    for (int i = 42; i <= 47; i++) dies(i);
    puts("native v2 activation ledger passed");
    return 0;
}

/* AI-authored safe env-detach unit coverage: ordinary detached values and
 * a bounded untrusted env on an ordinary valid fiber. Never runs invalid code. */
#include ENV_DETACH_AMALGAMATION
#include <assert.h>

int main(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender fn;
    assert(!bender_dostring(env, "(fn [] nil)", "detach-unit", &fn));
    bender_gcroot(fn);
    BenderFiber *fiber = bender_fiber(bender_unwrap_function(fn), 16, 0, NULL);
    bender_gcroot(bender_wrap_fiber(fiber));

    BenderFuncEnv *detached = bender_gcalloc(BENDER_MEMORY_FUNCENV, sizeof(*detached));
    detached->offset = 0;
    detached->length = 1;
    detached->as.values = bender_malloc(sizeof(Bender));
    assert(detached->as.values);
    detached->as.values[0] = bender_wrap_integer(42);
    Bender *values = detached->as.values;
    bender_env_detach(detached);
    bender_env_detach(detached);
    assert(detached->offset == 0 && detached->length == 1);
    assert(detached->as.values == values && bender_unwrap_integer(values[0]) == 42);

    BenderFuncEnv *untrusted = bender_gcalloc(BENDER_MEMORY_FUNCENV, sizeof(*untrusted));
    untrusted->offset = -fiber->frame;
    untrusted->length = 1;
    untrusted->as.fiber = fiber;
    /* This ordinary fiber has no frame claiming the env; validation
     * empties it. Detach must stop there, not interpret the union as a fiber. */
    assert(fiber->frame > 0 && bender_fiber_frame(fiber)->env == NULL);
    bender_env_detach(untrusted);
    assert(!untrusted->offset && !untrusted->length && !untrusted->as.values);
    bender_env_detach(untrusted);
    bender_env_detach(NULL);
    bender_collect();
    bender_deinit();
    puts("AI-authored env detach validation/idempotence: passed");
    return 0;
}

/* AI-authored private, fixed-input host. The controller supplies only its
 * own freshly compiled unit; this is not an embedding or plugin interface. */
#include "state.h"
#include "fiber.h"
#include "desktop-unit.h"
#include "probe.h"
#include <assert.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char reciprocal[] =
    "(fn [a b z] (var s z) (for i a b (+= s (/ 1.0 (* i i)))) s)";

static BenderFunction *load_fn(BenderTable *env, const char *text) {
    Bender fn;
    assert(!bender_dostring(env, text, "<quiet-continuation>", &fn));
    assert(bender_checktype(fn, BENDER_FUNCTION));
    bender_gcroot(fn);
    return bender_unwrap_function(fn);
}

static BenderFiber *fiber(BenderFunction *f, int argc, const Bender *args) {
    BenderFiber *result = bender_fiber(f, 64, argc, args);
    assert(result && !result->shared_stack);
    bender_gcroot(bender_wrap_fiber(result));
    return result;
}

static const Unit *load_unit(const char *path, const QuietUnitStats *(**stats)(void)) {
    void *handle = dlopen(path, RTLD_NOW | RTLD_LOCAL | RTLD_FIRST);
    if (!handle) fprintf(stderr, "%s\n", dlerror());
    assert(handle);
    const Unit *(*get)(void) = (const Unit *(*)(void))dlsym(handle, "desktop_jit_unit");
    *stats = (const QuietUnitStats *(*)(void))dlsym(handle, "quiet_unit_stats");
    assert(get && *stats);
    const Unit *unit = get();
    Dl_info getter_image, code_image, stats_image;
    const uint32_t layout[] = DESKTOP_LAYOUT;
    assert(unit && unit->version == 1 && unit->bytes == sizeof(Unit) &&
           !memcmp(unit->layout, layout, sizeof layout) && unit->matches == bender_native_matches &&
           unit->entries && unit->ops && !unit->entries() && !unit->ops() && unit->code &&
           unit->code->execute && !unit->code->known_capture_mask);
    assert(dladdr((const void *)get, &getter_image) &&
           dladdr((const void *)unit->code->execute, &code_image) &&
           dladdr((const void *)*stats, &stats_image) &&
           getter_image.dli_fbase == code_image.dli_fbase &&
           getter_image.dli_fbase == stats_image.dli_fbase && !strcmp(getter_image.dli_fname, path));
    return unit; /* The image stays loaded through VM teardown. */
}

int main(int argc, char **argv) {
    assert(argc == 3 || argc == 4);
    int mode = atoi(argv[1]), test = atoi(argv[2]);
    assert(mode >= QT_OFF && mode <= QT_CARRY && test >= QT_CLOSED && test <= QT_INTERRUPT_RETRY);
    assert(argc == 4 || (mode == QT_OFF && test == QT_CLOSED));
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    BenderFunction *f = load_fn(env, reciprocal);
    BenderFunction *peer_fn = load_fn(env, "(fn [] 17)");
    const Bender args[] = {bender_wrap_number(1), bender_wrap_number(100001), bender_wrap_number(0)};
    const Bender small[] = {bender_wrap_number(1), bender_wrap_number(2), bender_wrap_number(0)};
    Bender warm;
    assert(!f->def->native_code && BENDER_SIGNAL_OK == bender_pcall(f, 3, small, &warm, NULL));
    assert(bender_unwrap_number(warm) == 1 && !f->def->native_code);
    const QuietUnitStats *(*stats)(void) = NULL;
    const Unit *unit = argc == 4 ? load_unit(argv[3], &stats) : NULL;
    if (unit) {
        assert(bender_native_region_allowed(unit->code, 0) &&
               bender_native_region_allowed(unit->code, QT_LATCH) &&
               bender_native_register(f, unit->code) && f->def->native_code == unit->code);
    }
    BenderFiber *target = fiber(f, 3, args);
    BenderFiber *peer = test == QT_PEER || test == QT_TIMER ? fiber(peer_fn, 0, NULL) : NULL;
    assert(qt_drive(target, peer, unit ? unit->code : NULL, mode, test) == BENDER_STATUS_DEAD);
    assert(!target->frame && bender_checktype(target->last_value, BENDER_NUMBER));
    if (peer) {
        assert(bender_fiber_status(peer) == BENDER_STATUS_DEAD && bender_unwrap_number(peer->last_value) == 17);
        bender_gcunroot(bender_wrap_fiber(peer));
    }
    printf("answer %016llx %u %d %llu %llu\n", (unsigned long long)target->last_value.u64,
           target->sched_id, bender_vm.quantum_remaining,
           (unsigned long long)bender_native_exit_stat(JOP_DIVIDE),
           (unsigned long long)bender_native_exit_stat(JOP_RETURN));
    if (unit) {
        const QuietUnitStats *v = stats();
        assert(v->ops == unit->ops());
        printf("unit %llu %llu %llu %llu %llu %llu %llu",
               (unsigned long long)unit->entries(), (unsigned long long)v->edges,
               (unsigned long long)v->fallbacks, (unsigned long long)v->ops,
               (unsigned long long)v->vmexits, (unsigned long long)v->conts,
               (unsigned long long)v->retries);
        for (unsigned i = 0; i < QT_WORDS; ++i) printf(" %llu", (unsigned long long)v->retired[i]);
        puts("");
    }
    qt_report();
    assert(!bender_native_registry_count());
    bender_gcunroot(bender_wrap_fiber(target));
    bender_gcunroot(bender_wrap_function(f));
    bender_gcunroot(bender_wrap_function(peer_fn));
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
}

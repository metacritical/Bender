/* AI-authored warm-call harness; also linked unchanged to the stock runtime.
 * No per-quantum instrumentation or benchmark clock on the fiber. */
#include "state.h"
#include "fiber.h"
#include "desktop-unit.h"
#include "probe.h"
#include <assert.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define EXPECTED UINT64_C(0x3ffa519be5fbb345)
static const char source[] = "(fn [a b z] (var s z) (for i a b (+= s (/ 1.0 (* i i)))) s)";

static const Unit *load(const char *path) {
    void *handle = dlopen(path, RTLD_NOW | RTLD_LOCAL | RTLD_FIRST);
    if (!handle) fprintf(stderr, "%s\n", dlerror());
    assert(handle);
    const Unit *(*get)(void) = (const Unit *(*)(void))dlsym(handle, "desktop_jit_unit");
    assert(get && !dlsym(handle, "quiet_unit_stats"));
    const Unit *unit = get();
    const uint32_t layout[] = DESKTOP_LAYOUT;
    Dl_info getter_image, code_image;
    assert(unit && unit->version == 1 && unit->bytes == sizeof(Unit) &&
           !memcmp(unit->layout, layout, sizeof layout) && unit->matches == bender_native_matches &&
           unit->entries && unit->ops && unit->code && unit->code->execute &&
           !unit->code->known_capture_mask && !unit->entries() && !unit->ops());
    assert(dladdr((const void *)get, &getter_image) &&
           dladdr((const void *)unit->code->execute, &code_image) &&
           getter_image.dli_fbase == code_image.dli_fbase &&
           !strcmp(getter_image.dli_fname, path));
    return unit;
}

static uint64_t execute(BenderFunction *fn, const BenderNativeCode *code, int mode,
                        BenderFiber **previous, uint64_t returns) {
    const Bender args[] = {bender_wrap_number(1), bender_wrap_number(100001), bender_wrap_number(0)};
    BenderFiber *f = bender_fiber(fn, 64, 3, args);
    assert(f && !f->shared_stack);
    bender_gcroot(bender_wrap_fiber(f));
    uint64_t epoch = bender_vm.native_epoch;
#ifdef QT_STOCK
    (void)mode;
    int status = bender_loop_fiber(f);
#else
    int status = qt_drive(f, NULL, code, mode, QT_CLOSED);
#endif
    assert(status == BENDER_STATUS_DEAD && !f->frame && f->last_value.u64 == EXPECTED);
    assert(f->sched_id == 503 && bender_vm.quantum_remaining == 98 &&
           bender_vm.native_epoch - epoch == 503 && fn->def->native_code == code &&
           bender_native_exit_stat(JOP_RETURN) == returns &&
           !bender_native_exit_stat(JOP_DIVIDE));
    /* Keep the existing root_exit_fiber pointer live until the next call
     * to bender_loop_fiber replaces it. No previous fiber is scheduled. */
    if (*previous) bender_gcunroot(bender_wrap_fiber(*previous));
    *previous = f;
    return f->last_value.u64;
}

static uint64_t now(void) {
    return clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
}

int main(int argc, char **argv) {
    assert(argc == 6);
    int mode = atoi(argv[1]), warmups = atoi(argv[3]), calls = atoi(argv[4]);
    int check_only = !strcmp(argv[5], "check");
    assert((check_only || !strcmp(argv[5], "measure")) && mode >= QT_OFF && mode <= QT_CARRY &&
           warmups > 0 && warmups <= 8192 && calls > 0 && calls <= 8192);
#ifdef QT_STOCK
    assert(mode == QT_OFF);
#endif
    uint64_t init = check_only ? 0 : now();
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender value;
    assert(!bender_dostring(env, source, "<quiet-timed>", &value) && bender_checktype(value, BENDER_FUNCTION));
    bender_gcroot(value);
    BenderFunction *fn = bender_unwrap_function(value);
    const Bender small[] = {bender_wrap_number(1), bender_wrap_number(2), bender_wrap_number(0)};
    Bender warm;
    assert(!fn->def->native_code && BENDER_SIGNAL_OK == bender_pcall(fn, 3, small, &warm, NULL));
    assert(bender_unwrap_number(warm) == 1 && !fn->def->native_code && bender_vm.quantum == 1);
    const Unit *unit = load(argv[2]);
    assert(bender_native_region_allowed(unit->code, 0) &&
           bender_native_region_allowed(unit->code, QT_LATCH) &&
           !bender_native_registry_count() && bender_native_register(fn, unit->code));
    uint64_t setup = check_only ? 0 : now() - init;

    BenderFiber *previous = NULL;
    uint64_t warm_checksum = 0, checksum = 0;
    for (int i = 0; i < warmups; ++i)
        warm_checksum += execute(fn, unit->code, mode, &previous, (uint64_t)i + 1);
    uint64_t start = check_only ? 0 : now();
    for (int i = 0; i < calls; ++i)
        checksum += execute(fn, unit->code, mode, &previous, (uint64_t)warmups + i + 1);
    uint64_t elapsed = check_only ? 0 : now() - start;
    assert(!unit->entries() && !unit->ops() && !bender_native_registry_count());
    printf("{\"bits\":\"%016llx\",\"warmups\":%d,\"calls\":%d,\"setup_ns\":%llu,\"batch_ns\":%llu,"
           "\"warm_checksum\":\"%016llx\",\"checksum\":\"%016llx\"}\n",
           (unsigned long long)previous->last_value.u64, warmups, calls, (unsigned long long)setup,
           (unsigned long long)elapsed, (unsigned long long)warm_checksum, (unsigned long long)checksum);
    bender_vm.root_exit_fiber = NULL;
    bender_gcunroot(bender_wrap_fiber(previous));
    bender_gcunroot(value);
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
}

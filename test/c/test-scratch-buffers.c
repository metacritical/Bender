/* Build runtime with -DBENDER_ALLOC_COUNT; this tests GC births, not live
 * blocks (which can hide allocations by collecting during the window).
 * Run with BENDER_SCRATCH_BUFFERS=0 and argument old to test the kill switch. */
#include <bender.h>
#include "state.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static BenderCFunction builders[5];
static int old_path;
static Bender probe(int32_t argc, Bender *argv) {
    (void) argc; (void) argv;
    const char *names[] = {"string", "describe", "symbol", "keyword", "string/format"};
    for (int j = 0; j < 5; j++) {
        Bender args[2] = {bender_cstringv(j == 4 ? "%V" : "scratch-test-"), bender_wrap_integer(42)};
        /* Warm cache + intern result before counting. */
        builders[j](2, args);
        uint64_t start = bender_vm.work_allocations;
        uint64_t buffers = bender_vm.alloc_count_buffers;
        for (int i = 0; i < 1000; i++) builders[j](2, args);
        uint64_t count = bender_vm.work_allocations - start;
        uint64_t temps = bender_vm.alloc_count_buffers - buffers;
        unsigned expected = (j == 2 || j == 3 ? 0 : 1000) + (old_path ? 1000 : 0);
        fprintf(stderr, "%s gc=%llu temp-buffers=%llu expected=%u\n", names[j],
                (unsigned long long) count, (unsigned long long) temps, expected);
        assert(count == expected);
        assert(temps == (old_path ? 1000u : 0u));
    }
    return bender_wrap_nil();
}
int main(int argc, char **argv) {
    old_path = argc > 1 && !strcmp(argv[1], "old");
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    const char *names[] = {"string", "describe", "symbol", "keyword", "string/format"};
    for (int j = 0; j < 5; j++) {
        Bender fn;
        bender_resolve(env, bender_csymbol(names[j]), &fn);
        assert(bender_checktype(fn, BENDER_CFUNCTION));
        builders[j] = bender_unwrap_cfunction(fn);
    }
    bender_def(env, "scratch-probe", bender_wrap_cfunction(probe), NULL);
    assert(!bender_dostring(env, "(scratch-probe)", "scratch-test", NULL));
    bender_deinit();
    puts("scratch allocation counts ok");
    return 0;
}

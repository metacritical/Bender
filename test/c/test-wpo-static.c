/* AI-authored two-archive link test. No Bender runtime is embedded in either. */
#include "unit-runtime.h"
#include <assert.h>
#include <stdio.h>

BenderUnits *bender_first_new(BenderTable *);
BenderUnits *bender_second_new(BenderTable *);

int main(void) {
    bender_init();
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    BenderUnits *a = bender_first_new(env);
    BenderUnits *b = bender_second_new(env);
    assert(a && b && a != b);
    Bender arg = bender_wrap_integer(21), out;
    assert(!bender_units_call(a, 0, 0, 1, &arg, &out));
    assert(bender_equals(out, bender_wrap_integer(42)));
    bender_units_free(a);
    bender_collect();
    assert(!bender_units_call(b, 3, 0, 1, &arg, &out));
    assert(bender_equals(out, bender_wrap_integer(42)));
    arg = bender_cstringv("sum");
    assert(!bender_units_call(b, 0, 0, 1, &arg, &out));
    bender_units_free(b);
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
    return 0;
}

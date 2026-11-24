/* AI-authored: disabled hooks must not evaluate unused arguments. */
#include "callprof.h"
#include <assert.h>
static int execute(int *n) { return ++*n; }
int main(void) {
    int n = 0;
    BENDER_CALLPROF_NOTE(++n);
    BENDER_CALLPROF_INIT();
    assert(BENDER_CALLPROF_CREATE(++n, execute(&n), ++n) == 1);
    assert(n == 1);
    return 0;
}

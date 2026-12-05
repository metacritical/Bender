/* AI-authored observation hook for the format-fusion differential. The
 * generated C is identical between arms except that the oracle replaces the
 * helper call with `int nxhit_ = 0;`. Instrumentation is never timed. */
#include <stdio.h>

static unsigned long long ff_hits, ff_refusals, ff_parks;

void ff_observe(int status) {
    if (status > 0) ++ff_hits;
    else if (status == 0) ++ff_refusals;
    else ++ff_parks;
}

__attribute__((destructor)) static void ff_report(void) {
    fprintf(stderr, "ff: hits=%llu refusals=%llu parks=%llu\n",
            ff_hits, ff_refusals, ff_parks);
}

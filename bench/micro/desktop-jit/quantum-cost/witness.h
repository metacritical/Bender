/* AI-authored scratch-only attribution. Sample one genuine strip expiry per
 * 127 and finish the sample only after the original latch has been retried. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
static int w_active,w_next;
static unsigned w_due,w_done;
static uint64_t w_last,w_ns[8];
__attribute__((visibility("default"))) void bender_screen_mark(int step) {
    if (!w_active) return;
    if (!step) {
        if (w_next) abort();
        if ((++w_due % 127u)!=1u) return;
    } else if (step!=w_next) return;
    uint64_t now=clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW);
    if (step) w_ns[step]+=now-w_last;
    w_last=now;
    if (step==7) { ++w_done; w_next=0; }
    else w_next=step+1;
}

void bender_screen_start(void) { w_active=1; }
void bender_screen_finish(void) {
    if (w_next || !w_done) abort();
    w_active=0;
    printf("sampled %u\nstrip_expiries %u\nsegments_ns",w_done,w_due);
    for (int i=1;i<=7;i++) printf(" %.3f",(double)w_ns[i]/w_done);
    putchar('\n');
    uint64_t t=clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW);
    for (volatile int i=0;i<10000;i++) (void)clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW);
    printf("clock_loop_ns %.3f\n",(clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW)-t)/10000.0);
}

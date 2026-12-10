/* AI-authored CLOCK_MONOTONIC API probe; does not run a workload. */
#define _POSIX_C_SOURCE 200809L
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#define NS UINT64_C(1000000000)

static int as_ns(struct timespec t, uint64_t *ns) {
    if (t.tv_sec < 0 || t.tv_nsec < 0 || (uint64_t)t.tv_nsec >= NS ||
            (uint64_t)t.tv_sec > (UINT64_MAX - (uint64_t)t.tv_nsec) / NS) return 0;
    *ns = (uint64_t)t.tv_sec * NS + (uint64_t)t.tv_nsec;
    return 1;
}

int main(void) {
    struct timespec t;
    uint64_t resolution, prior, best = UINT64_MAX;
    unsigned positive = 0;
    if (clock_getres(CLOCK_MONOTONIC, &t) || !as_ns(t, &resolution) || !resolution ||
            clock_gettime(CLOCK_MONOTONIC, &t) || !as_ns(t, &prior)) return 2;
    for (unsigned i = 0; i < 2048; ++i) {
        uint64_t now;
        if (clock_gettime(CLOCK_MONOTONIC, &t) || !as_ns(t, &now) || now < prior) return 2;
        if (now > prior) {
            uint64_t delta = now - prior;
            if (delta < best) best = delta;
            ++positive;
        }
        prior = now;
    }
    if (!positive) return 3;
    printf("hex-clock-v1 c 2048 1000000000 %" PRIu64 " %u\n", best, positive);
    printf("hex-clock-res-v1 c %" PRIu64 "\n", resolution);
    return fflush(stdout) != 0;
}

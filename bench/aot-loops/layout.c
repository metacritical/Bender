/* AI-authored strict binary64 reference for layout.ben. */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <float.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

_Static_assert(FLT_RADIX == 2 && DBL_MANT_DIG == 53 && DBL_MAX_EXP == 1024 &&
               sizeof(double) == sizeof(uint64_t) && FLT_EVAL_METHOD == 0,
               "requires binary64 double without excess precision");
#ifdef __FAST_MATH__
#error "build without fast math"
#endif

static double layout_pair(double n, double seed) {
    double a[] = {seed, 0.25};
    double b[] = {0.5, 0.75};
    double *alias_a = a;
    double *alias_b = b;
#ifdef LAYOUT_INDEXED
    unsigned key = 0;
#endif
#ifdef LAYOUT_NESTED
    double i = 0;
    while (i < n) {
        double end = i + 4;
        if (end > n) end = n;
        for (; i < end; ++i) {
#else
    for (double i = 0; i < n; ++i) {
#endif
#ifdef LAYOUT_INDEXED
        unsigned other = 1 - key;
        alias_a[key] = a[key] * 0.875 + b[key] * 0.125;
        b[other] = alias_b[other] * 0.75 + (alias_a[key] * 0.125 + i * 0.000244140625);
        alias_b[key] = a[other];
        a[other] = alias_a[other] * 0.75 + alias_b[other] * 0.25;
        key = other;
#else
        alias_a[0] = a[0] * 0.875 + b[0] * 0.125;
        b[1] = alias_b[1] * 0.75 + (alias_a[0] * 0.125 + i * 0.000244140625);
        alias_b[0] = a[1];
        a[1] = alias_a[1] * 0.75 + alias_b[1] * 0.25;
#endif
#ifdef LAYOUT_NESTED
        }
#endif
    }
    return (a[0] + alias_a[1]) + (alias_b[0] + b[1]);
}

/* Keep actual calls, and prevent the untimed warmup from being deleted. */
static double (*volatile active_kernel)(double, double) = layout_pair;
static volatile double checksum_sink;

static double batch(double n, uint64_t calls) {
    double (*kernel)(double, double) = active_kernel;
    double checksum = 0;
    for (uint64_t i = 0; i < calls; ++i) {
        checksum += kernel(n, (double) (1 + i % 16) * 0.125);
    }
    checksum_sink = checksum;
    return checksum;
}

static struct timespec monotonic_now(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        perror("clock_gettime");
        exit(EXIT_FAILURE);
    }
    return now;
}

static int parse_arg(const char *text, uint64_t *value) {
    if (*text == '\0' || text[strspn(text, "0123456789")] != '\0') {
        return 0;
    }
    errno = 0;
    uintmax_t parsed = strtoumax(text, NULL, 10);
    if (errno || parsed > UINT64_C(9007199254740991)) {
        return 0;
    }
    *value = (uint64_t) parsed;
    return 1;
}

int main(int argc, char **argv) {
    uint64_t n, calls;
    if ((argc != 3 && argc != 4) || !parse_arg(argv[1], &n) ||
        !parse_arg(argv[2], &calls) || (argc == 4 && strcmp(argv[3], "time"))) {
        fputs("usage: layout n calls [time]\n", stderr);
        return EXIT_FAILURE;
    }
    int timed = argc == 4;
    struct timespec start;
    if (timed) {
        batch((double) n, 64);
        start = monotonic_now();
    }
    double checksum = batch((double) n, calls);
    double ms = 0;
    if (timed) {
        struct timespec end = monotonic_now();
        ms = 1e3 * (double) (end.tv_sec - start.tv_sec)
           + 1e-6 * (double) (end.tv_nsec - start.tv_nsec);
    }
    uint64_t bits;
    memcpy(&bits, &checksum, sizeof(bits));
    printf("%016" PRIx64 ",%.6f\n", bits, ms);
    return EXIT_SUCCESS;
}

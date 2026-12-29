/* AI-authored strict binary64 peer for bench/wpo_semantic_loops.ben. */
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
#error "build with strict floating-point flags (see README.md)"
#endif

static double reduction(double n) {
    double sum = 0.0;
    for (double i = 0.0; i < n; i += 1.0) {
        sum += i;
    }
    return sum;
}

static double midpoint(double n) {
    double sum = 0.0;
    for (double i = 0.0; i < n; i += 1.0) {
        double x = (2.0 * i + 1.0) / (2.0 * n);
        sum += 4.0 / (1.0 + x * x);
    }
    return sum / n;
}

static double swap(double n) {
    double a = 1.0;
    double b = 2.0;
    for (double i = 0.0; i < n; i += 1.0) {
        double old = a;
        a = b;
        b = old;
    }
    return a;
}

typedef double (*kernel_fn)(double);

/* Load the dispatch target once per batch so the compiler cannot reuse the
 * warmup batch or specialize the timed batch to a known kernel. */
static kernel_fn volatile active_kernel;
static volatile double checksum_sink;

static double run_calls(double n, uint64_t calls) {
    kernel_fn invoke = active_kernel;
    double sum = 0.0;
    for (uint64_t i = 0; i < calls; ++i) {
        sum += invoke(n - (double) (i % 64));
    }
    checksum_sink = sum;
    return sum;
}

static struct timespec monotonic_now(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        perror("clock_gettime");
        exit(EXIT_FAILURE);
    }
    return now;
}

static void measure(const char *name, kernel_fn kernel, double n, uint64_t calls) {
    active_kernel = kernel;
    run_calls(n, 64);
    struct timespec start = monotonic_now();
    double sum = run_calls(n, calls);
    struct timespec end = monotonic_now();
    double elapsed_ms = 1e3 * (double) (end.tv_sec - start.tv_sec)
                      + 1e-6 * (double) (end.tv_nsec - start.tv_nsec);
    uint64_t bits;
    memcpy(&bits, &sum, sizeof(bits));
    printf("%s,%016" PRIx64 ",%.6f\n", name, bits, elapsed_ms);
}

static int parse_arg(const char *text, uint64_t min, uint64_t *value) {
    if (*text == '\0' || text[strspn(text, "0123456789")] != '\0') {
        return 0;
    }
    errno = 0;
    uintmax_t parsed = strtoumax(text, NULL, 10);
    if (errno || parsed < min || parsed > UINT64_C(9007199254740991)) {
        return 0;
    }
    *value = (uint64_t) parsed;
    return 1;
}

int main(int argc, char **argv) {
    uint64_t n;
    uint64_t calls;
    if (argc != 3 || !parse_arg(argv[1], 64, &n) || !parse_arg(argv[2], 0, &calls)) {
        fputs("usage: loops n calls (decimal integers; 64 <= n, 0 <= calls,"
              " both <= 9007199254740991)\n", stderr);
        return EXIT_FAILURE;
    }
    measure("reduction", reduction, (double) n, calls);
    measure("midpoint", midpoint, (double) n, calls);
    measure("swap", swap, (double) n, calls);
    return EXIT_SUCCESS;
}

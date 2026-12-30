/* AI-authored C11/Clang peer for the pair-count benchmark. */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define TUPLE_LENGTH(tuple) ((int64_t) (sizeof(tuple) / sizeof((tuple)[0])))

/* Keep the calls and their results opaque to the batch optimizer without
 * making the local tuples escape or adding instructions to the kernels. */
__attribute__((noinline))
static int64_t pair_count(int64_t x, int64_t y) {
    const int64_t tuple[] = {x, y};
    int64_t result = TUPLE_LENGTH(tuple);
    __asm__ volatile("" : "+r"(result) : : "memory");
    return result;
}

__attribute__((noinline))
static int64_t pair_observe(int64_t x, int64_t y) {
    const int64_t tuple[] = {x, y};
    (void) TUPLE_LENGTH(tuple);
    int64_t result = tuple[1];
    __asm__ volatile("" : "+r"(result) : : "memory");
    return result;
}

__attribute__((noinline))
static int64_t pair_sum(int64_t x, int64_t y) {
    const int64_t tuple[] = {x, y};
    int64_t result = tuple[0] + TUPLE_LENGTH(tuple);
    __asm__ volatile("" : "+r"(result) : : "memory");
    return result;
}

static int64_t run_batch(int64_t n) {
    int64_t checksum = 0;
    for (int64_t i = 0; i < n; ++i) {
        int64_t x = i - 1000;
        int64_t y = 2 * i + 3;
        checksum += pair_count(x, y) + pair_observe(x, y) + pair_sum(x, y);
    }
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

static int64_t parse_count(const char *text) {
    if (*text == '\0' || text[strspn(text, "0123456789")] != '\0') {
        return -1;
    }
    errno = 0;
    intmax_t value = strtoimax(text, NULL, 10);
    return errno == 0 && value <= INT32_MAX ? (int64_t) value : -1;
}

int main(int argc, char **argv) {
    int64_t n = argc == 2 ? parse_count(argv[1]) : -1;
    if (n < 0) {
        fputs("usage: control N (decimal integer, 0 <= N <= 2147483647)\n", stderr);
        return EXIT_FAILURE;
    }

    /* Each iteration contributes 3*i - 993. The cap keeps intermediates in int64_t. */
    int64_t expected = 3 * (n * (n - 1) / 2) - 993 * n;
    int64_t warm = run_batch(n);
    struct timespec start = monotonic_now();
    int64_t checksum = run_batch(n);
    struct timespec end = monotonic_now();
    if (warm != expected || checksum != expected) {
        fputs("pair-count checksum mismatch\n", stderr);
        return EXIT_FAILURE;
    }

    double elapsed_ms = 1e3 * (double) (end.tv_sec - start.tv_sec)
                      + 1e-6 * (double) (end.tv_nsec - start.tv_nsec);
    printf("%" PRId64 ",%.6f\n", checksum, elapsed_ms);
    return EXIT_SUCCESS;
}

/* AI-authored C11/Clang peer for the join-length benchmark. */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct {
    int64_t items[2];
} Pair;

#define TUPLE_LENGTH(tuple) ((int64_t) (sizeof(tuple) / sizeof((tuple)[0])))

/* Keep calls and results opaque to the batch optimizer without making
 * the local pairs escape or adding instructions to the kernels. */
__attribute__((noinline))
static int64_t pair_count(bool flag, int64_t x, int64_t y) {
    const Pair p = flag ? (Pair){{x, y}} : (Pair){{y, x}};
    int64_t result = TUPLE_LENGTH(p.items);
    __asm__ volatile("" : "+r"(result) : : "memory");
    return result;
}

__attribute__((noinline))
static int64_t pair_observe(bool flag, int64_t x, int64_t y) {
    const Pair p = flag ? (Pair){{x, y}} : (Pair){{y, x}};
    (void) TUPLE_LENGTH(p.items);
    int64_t result = p.items[1];
    __asm__ volatile("" : "+r"(result) : : "memory");
    return result;
}

__attribute__((noinline))
static int64_t pair_sum(bool flag, int64_t x, int64_t y) {
    const Pair p = flag ? (Pair){{x, y}} : (Pair){{y, x}};
    int64_t result = p.items[0] + TUPLE_LENGTH(p.items);
    __asm__ volatile("" : "+r"(result) : : "memory");
    return result;
}

static int64_t run_batch(int64_t n) {
    int64_t checksum = 0;
    for (int64_t i = 0; i < n; ++i) {
        bool flag = (i & 1) == 0;
        int64_t x = i - 1000;
        int64_t y = 2 * i + 3;
        checksum += pair_count(flag, x, y);
        checksum += pair_observe(flag, x, y);
        checksum += pair_sum(flag, x, y);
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

/* The aggregate checksum cannot distinguish swapped arms. */
static int check_arms(void) {
    if (pair_count(true, -7, 11) != 2 ||
        pair_observe(true, -7, 11) != 11 ||
        pair_sum(true, -7, 11) != -5) {
        fputs("join-length true arm mismatch\n", stderr);
        return EXIT_FAILURE;
    }
    if (pair_count(false, -7, 11) != 2 ||
        pair_observe(false, -7, 11) != -7 ||
        pair_sum(false, -7, 11) != 13) {
        fputs("join-length false arm mismatch\n", stderr);
        return EXIT_FAILURE;
    }
    puts("ok");
    return EXIT_SUCCESS;
}

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "--check") == 0) {
        return check_arms();
    }
    int64_t n = argc == 2 ? parse_count(argv[1]) : -1;
    if (n < 0) {
        fputs("usage: control N (decimal integer, 0 <= N <= 2147483647) or --check\n", stderr);
        return EXIT_FAILURE;
    }

    /* Each iteration contributes 3*i - 993. The cap keeps intermediates in int64_t. */
    int64_t expected = 3 * (n * (n - 1) / 2) - 993 * n;
    int64_t warm = run_batch(n);
    struct timespec start = monotonic_now();
    int64_t checksum = run_batch(n);
    struct timespec end = monotonic_now();
    if (warm != expected || checksum != expected) {
        fputs("join-length checksum mismatch\n", stderr);
        return EXIT_FAILURE;
    }

    double elapsed_ms = 1e3 * (double) (end.tv_sec - start.tv_sec)
                      + 1e-6 * (double) (end.tv_nsec - start.tv_nsec);
    printf("%" PRId64 ",%.6f\n", checksum, elapsed_ms);
    return EXIT_SUCCESS;
}

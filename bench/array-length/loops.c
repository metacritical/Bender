/* AI-authored C11/Clang peer for cyclic SSA array calls. */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct {
    int32_t count;
    double items[5];
} Array;

/* Keep the call boundaries and runtime loads, including across batches. */
__attribute__((noinline))
double array_sum(const Array *items) {
    __asm__ volatile("" : : : "memory");
    double sum = 0.0;
    for (int32_t i = 0; i < items->count; ++i) {
        sum += items->items[i];
    }
    return sum;
}

__attribute__((noinline))
double array_dot(const Array *left, const Array *right) {
    __asm__ volatile("" : : : "memory");
    double sum = 0.0;
    for (int32_t i = 0; i < left->count; ++i) {
        sum += left->items[i] * right->items[i];
    }
    return sum;
}

__attribute__((noinline))
double array_scaled_sum(const Array *items, double scale) {
    __asm__ volatile("" : : : "memory");
    double sum = 0.0;
    for (int32_t i = 0; i < items->count; ++i) {
        sum += items->items[i] * scale;
    }
    return sum;
}

static double batch(int64_t n, const Array *a3, const Array *a5, const Array *b) {
    double total = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        const Array *a = (i & 1) == 0 ? a3 : a5;
        double scale = (double) (1 + (i & 3));
        double sum = array_sum(a);
        double dot = array_dot(a, b);
        double scaled = array_scaled_sum(a, scale);
        total += sum + dot + scaled;
    }
    return total;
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
    return errno == 0 && value >= 1 && value <= 1000000 ? (int64_t) value : -1;
}

static const int32_t prefix[] = {0, 34, 82, 126};

static double expected(int64_t n) {
    return (double) (200 * (n / 4) + prefix[n % 4]);
}

static void check_loops(Array *a3, const Array *a5, const Array *b) {
    Array empty = {0};
    if (array_sum(&empty) != 0.0 || array_dot(&empty, b) != 0.0 ||
        array_scaled_sum(&empty, 2.0) != 0.0 ||
        array_sum(a3) != 5.0 || array_dot(a3, b) != 24.0 ||
        array_scaled_sum(a3, 2.0) != 10.0 ||
        array_sum(a5) != 13.0 || array_dot(a5, b) != 9.0 ||
        array_scaled_sum(a5, 2.0) != 26.0) {
        fputs("array-loop helper mismatch\n", stderr);
        exit(EXIT_FAILURE);
    }
    for (int64_t n = 0; n <= 4; ++n) {
        if (batch(n, a3, a5, b) != expected(n)) {
            fputs("array-loop batch mismatch\n", stderr);
            exit(EXIT_FAILURE);
        }
    }
    a3->items[1] = 6.0;
    if (array_sum(a3) != 12.0 || array_dot(a3, b) != 38.0 || array_scaled_sum(a3, 2.0) != 24.0) {
        fputs("array-loop updated element mismatch\n", stderr);
        exit(EXIT_FAILURE);
    }
}

int main(int argc, char **argv) {
    Array a3 = {.count = 3, .items = {2, -1, 4}};
    Array a5 = {.count = 5, .items = {1, 3, -2, 4, 7}};
    Array b = {.count = 5, .items = {3, 2, 5, -1, 2}};
    if (argc == 2 && strcmp(argv[1], "--check") == 0) {
        check_loops(&a3, &a5, &b);
        puts("ok");
        return EXIT_SUCCESS;
    }
    int64_t n = argc == 2 ? parse_count(argv[1]) : -1;
    if (n < 0) {
        fputs("usage: loops N (decimal integer, 1 <= N <= 1000000) or --check\n", stderr);
        return EXIT_FAILURE;
    }

    double warm = batch(n, &a3, &a5, &b);
    struct timespec start = monotonic_now();
    double checksum = batch(n, &a3, &a5, &b);
    struct timespec end = monotonic_now();
    if (warm != expected(n) || checksum != expected(n)) {
        fputs("array-loop checksum mismatch\n", stderr);
        return EXIT_FAILURE;
    }
    double elapsed_ms = 1e3 * (double) (end.tv_sec - start.tv_sec)
                      + 1e-6 * (double) (end.tv_nsec - start.tv_nsec);
    printf("%.0f,%.6f\n", checksum, elapsed_ms);
    return EXIT_SUCCESS;
}

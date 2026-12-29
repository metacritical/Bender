/* AI-authored C11/Clang peer for the array-length benchmark. */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct {
    int32_t count;
    double items[8];
} Array;

/* Keep the external call signatures and runtime length loads. The empty
 * barriers prevent call elimination without adding leaf instructions. */
__attribute__((noinline))
double plain_count(const Array *items) {
    __asm__ volatile("" : : : "memory");
    return (double) items->count;
}

__attribute__((noinline))
double scaled_count(double offset, const Array *items, double multiplier, double divisor) {
    __asm__ volatile("" : : : "memory");
    return (offset + (double) items->count * multiplier - 257.0) / divisor;
}

__attribute__((noinline))
double paired_count(const Array *left, const Array *right) {
    __asm__ volatile("" : : : "memory");
    return (double) left->count * 3.0 + (double) right->count;
}

static double run_batch(int64_t n, const Array *a3, const Array *a5, const Array *b) {
    double checksum = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        const Array *a = (i & 1) == 0 ? a3 : a5;
        double plain = plain_count(a);
        double scaled = scaled_count((double) i, a, 4.0, 2.0);
        double paired = paired_count(a, b);
        checksum += plain + scaled + paired;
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
    return errno == 0 && value >= 1 && value <= 1000000 ? (int64_t) value : -1;
}

static int check_lengths(Array *a3, const Array *a5, Array *b) {
    if (plain_count(a3) != 3.0 ||
        scaled_count(0.0, a3, 4.0, 2.0) != -122.5 ||
        paired_count(a3, b) != 16.0 ||
        plain_count(a5) != 5.0 ||
        scaled_count(1.0, a5, 4.0, 2.0) != -118.0 ||
        paired_count(a5, b) != 22.0) {
        fputs("array-length arm mismatch\n", stderr);
        return EXIT_FAILURE;
    }
    ++a3->count;
    --b->count;
    if (plain_count(a3) != 4.0 ||
        scaled_count(0.0, a3, 4.0, 2.0) != -120.5 ||
        paired_count(a3, b) != 18.0) {
        fputs("array-length mutated length mismatch\n", stderr);
        return EXIT_FAILURE;
    }
    puts("ok");
    return EXIT_SUCCESS;
}

int main(int argc, char **argv) {
    Array a3 = {.count = 3};
    Array a5 = {.count = 5};
    Array b = {.count = 7};
    if (argc == 2 && strcmp(argv[1], "--check") == 0) {
        return check_lengths(&a3, &a5, &b);
    }
    int64_t n = argc == 2 ? parse_count(argv[1]) : -1;
    if (n < 0) {
        fputs("usage: control N (decimal integer, 1 <= N <= 1000000) or --check\n", stderr);
        return EXIT_FAILURE;
    }

    /* Each iteration contributes i/2 - 103.5, plus 12 on odd i. */
    double expected = (double) n * (double) (n - 1) / 4.0
                    - 103.5 * (double) n + 12.0 * (double) (n / 2);
    double warm = run_batch(n, &a3, &a5, &b);
    struct timespec start = monotonic_now();
    double checksum = run_batch(n, &a3, &a5, &b);
    struct timespec end = monotonic_now();
    if (warm != expected || checksum != expected) {
        fputs("array-length checksum mismatch\n", stderr);
        return EXIT_FAILURE;
    }

    double elapsed_ms = 1e3 * (double) (end.tv_sec - start.tv_sec)
                      + 1e-6 * (double) (end.tv_nsec - start.tv_nsec);
    int precision = checksum == (double) (int64_t) checksum ? 0 : 1;
    printf("%.*f,%.6f\n", precision, checksum, elapsed_ms);
    return EXIT_SUCCESS;
}

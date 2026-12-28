/* AI-authored phase driver using the checked-in C workload and its exact
 * malloc, dSFMT and CBLAS calls. */
#define _POSIX_C_SOURCE 200809L
#include <float.h>
#include <time.h>

#define main upstream_main
#include "perf.c"
#undef main

static double marks[16];

static void fail(const char *what) {
    fprintf(stderr, "profile-matrix C: %s\n", what);
    exit(1);
}

static double now(void) {
    struct timespec time;
    if (clock_gettime(CLOCK_MONOTONIC, &time)) fail("cannot read monotonic clock");
    return (double)time.tv_sec + (double)time.tv_nsec / 1e9;
}

#include "stock-traced.h"

static FILE *open_matrix(const char *dir, const char *name, const char *mode) {
    char path[4096];
    if (snprintf(path, sizeof(path), "%s/%s", dir, name) >= (int)sizeof(path))
        fail("matrix artifact path too long");
    FILE *file = fopen(path, mode);
    if (!file) fail("cannot open matrix artifact");
    return file;
}

static double *matrix_alloc(int n) {
    double *data = malloc((size_t)n * n * sizeof(*data));
    if (!data) fail("matrix allocation failed");
    return data;
}

/* Interchange is row-major binary64, little-endian, independent of the
 * native column-major buffers that dSFMT and DGEMM actually use here. */
static void write_matrix(FILE *file, const double *data, int n, double *row) {
    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < n; ++j) row[j] = data[j*n + i];
        if (fwrite(row, sizeof(*row), n, file) != (size_t)n) fail("cannot write matrix");
    }
}

static void read_matrix(FILE *file, double *data, int n, double *row) {
    for (int i = 0; i < n; ++i) {
        if (fread(row, sizeof(*row), n, file) != (size_t)n) fail("short matrix input");
        for (int j = 0; j < n; ++j) data[j*n + i] = row[j];
    }
}

static void capture(const char *dir, int n, const double *c, dsfmt_t start) {
    /* Reconstruct the just-timed inputs outside the clock. The profile clone
     * differs only in its marks and retains the original frees of A and B. */
    dsfmt_global_data = start;
    double *a = myrand(n*n);
    double *b = myrand(n*n);
    dsfmt_global_data = start;
    double *stock = randmatmul(n);
    for (int i = 0; i < n*n; ++i) {
        if (!isfinite(c[i]) || !isfinite(stock[i]) ||
            fabs(c[i] - stock[i]) > 1e-12 + 1e-12 * fabs(stock[i]))
            fail("instrumented C product changed");
    }
    free(stock);
    FILE *file = open_matrix(dir, "c-native.bin", "wb");
    double *row = malloc((size_t)n * sizeof(*row));
    if (!row) fail("row buffer allocation failed");
    write_matrix(file, a, n, row);
    write_matrix(file, b, n, row);
    write_matrix(file, c, n, row);
    if (fclose(file)) fail("cannot close matrix artifact");
    free(row);
    free(a);
    free(b);
}

static void profile(const char *dir, int n, int samples, int warmups) {
    dsfmt_gv_init_gen_rand(0);
    printf("blas,%s\nthreads,%d\n", openblas_get_config(), openblas_get_num_threads());
    for (int i = 0; i < warmups + samples; ++i) {
        dsfmt_t start = dsfmt_global_data;
        marks[0] = now();
        double *c = profile_randmatmul(n);
        marks[13] = now();
        assert(0 <= c[0]);
        marks[14] = now();
        /* The final product must stay live for the untimed snapshot. Free it
         * after capture; record the duration of free itself, not capture. */
        if (i == warmups + samples - 1) capture(dir, n, c, start);
        double free_start = now();
        free(c);
        marks[15] = now() - free_start;
        if (i >= warmups) {
            printf("times");
            for (int j = 0; j < 15; ++j) printf(",%.17g", marks[j] - marks[0]);
            printf(",%.17g\n", marks[15]);
        }
    }
}

static void replay(const char *dir, int n) {
    double *a = matrix_alloc(n), *b = matrix_alloc(n), *c = matrix_alloc(n);
    double *row = malloc((size_t)n * sizeof(*row));
    if (!row) fail("row buffer allocation failed");
    FILE *file = open_matrix(dir, "bender-native.bin", "rb");
    read_matrix(file, a, n, row);
    read_matrix(file, b, n, row);
    if (fclose(file)) fail("cannot close matrix artifact");
    matrix_dgemm(n, a, b, c);
    file = open_matrix(dir, "c-replay.bin", "wb");
    write_matrix(file, a, n, row);
    write_matrix(file, b, n, row);
    write_matrix(file, c, n, row);
    if (fclose(file)) fail("cannot close matrix artifact");
    free(row);
    free(c);
    free(b);
    free(a);
}

int main(int argc, char **argv) {
    const uint16_t one = 1;
    if (sizeof(double) != 8 || DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024 ||
        *(const unsigned char *)&one != 1) fail("requires little-endian IEEE binary64");
    if (argc != 6) fail("expected profile|replay n artifact-dir samples warmups");
    int n = atoi(argv[2]), samples = atoi(argv[4]), warmups = atoi(argv[5]);
    if (n < 20 || n > 1000 || n % 2 || samples < 1 || samples > 100 || warmups < 0 || warmups > 100)
        fail("invalid dimensions or run count");
    if (!strcmp(argv[1], "profile"))
        profile(argv[3], n, samples, warmups);
    else if (!strcmp(argv[1], "replay"))
        replay(argv[3], n);
    else
        fail("expected profile or replay");
    return 0;
}

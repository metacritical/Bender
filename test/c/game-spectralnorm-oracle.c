/* AI-authored strict arithmetic reference for the local Game spectralnorm. */
#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static uint64_t terms;

/* Denominator progression uses triangular-number first differences. */
static void apply(int n, const double *src, double *dst, int transpose, int direct) {
    for (int row = 0; row < n; ++row) {
        uint64_t r = (uint64_t)row;
        uint64_t d = r * (r + 1) / 2 + 1 + (transpose ? 0 : r);
        uint64_t delta = r + 1 + (unsigned)transpose;
        double sum = 0.0;
        for (int col = 0; col < n; ++col) {
            double term = direct ? src[col] / (double)d : (1.0 / (double)d) * src[col];
            sum += term;
            d += delta++;
        }
        uint64_t end = r + (uint64_t)n;
        if (d != end * (end + 1) / 2 + 1 + (transpose ? (uint64_t)n : r)) {
            fputs("denominator progression failed\n", stderr);
            exit(2);
        }
        dst[row] = sum;
    }
    terms += (uint64_t)n * (uint64_t)n;
}

static double estimate(int n, int direct) {
    double *buf = malloc(3 * (size_t)n * sizeof(double));
    if (!buf) {
        fputs("could not allocate oracle buffers\n", stderr);
        exit(2);
    }
    double *u = buf, *v = u + n, *tmp = v + n;
    for (int i = 0; i < n; ++i) u[i] = 1.0;
    terms = 0;
    for (int k = 0; k < 20; ++k) {
        apply(n, k % 2 ? v : u, tmp, 0, direct);
        apply(n, tmp, k % 2 ? u : v, 1, direct);
    }
    double uv = 0.0, vv = 0.0;
    for (int i = 0; i < n; ++i) {
        uv += u[i] * v[i];
        vv += v[i] * v[i];
    }
    free(buf);
    return sqrt(uv / vv);
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    if (FLT_RADIX != 2 || DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024 ||
        FLT_EVAL_METHOD != 0 || fegetround() != FE_TONEAREST) {
        fputs("require binary64 evaluation with nearest rounding\n", stderr);
        return 2;
    }
    char *end;
    long size = strtol(argv[1], &end, 10);
    if (*end || size < 1 || size > 5500) return 2;
    int n = (int)size;
    double value = estimate(n, 0);
    if (!isfinite(value)) return 2;
    printf("%.9f\n", value);
    fprintf(stderr, "reciprocal %llu %a\n", (unsigned long long)terms, value);
    if (n <= 128) {
        double direct = estimate(n, 1);
        if (!isfinite(direct)) return 2;
        fprintf(stderr, "direct %llu %a\n", (unsigned long long)terms, direct);
    }
    return 0;
}

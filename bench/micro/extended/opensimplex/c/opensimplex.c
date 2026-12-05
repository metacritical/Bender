/* AI-authored implementation (agent-generated) of 2D OpenSimplex noise in C.
 * Algorithm: OpenSimplex noise by Kurt Spencer, released into the public domain
 * (https://gist.github.com/KdotJPG/b1270127455a94ac5d19).  Written for this suite from the
 * published algorithm; no third-party source file is copied.
 * Workload: for each pass p (seed = p) evaluate a 1024x1024 grid at (x/64, y/64) and
 * accumulate all samples; print the grand total with 6 decimals.
 * Usage: opensimplex PASSES
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

#define STRETCH (-0.211324865405187)
#define SQUISH (0.366025403784439)
#define NORM 47.0

static const int GRAD[16] = { 5, 2, 2, 5, -5, 2, -2, 5, 5, -2, 2, -5, -5, -2, -2, -5 };

static int perm[256];

static int floor_i(double v) { int i = (int)v; return v < i ? i - 1 : i; }

/* Permutation shuffled by a 64-bit LCG seeded with the pass number. */
static void seed_perm(int seed) {
    int src[256];
    uint64_t s = (uint64_t)(int64_t)seed;
    for (int i = 0; i < 256; i++) src[i] = i;
    for (int k = 0; k < 3; k++) s = s * 6364136223846793005ULL + 1442695040888963407ULL;
    for (int i = 255; i >= 0; i--) {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        int r = (int)(((int64_t)s + 31) % (i + 1));
        if (r < 0) r += i + 1;
        perm[i] = src[r];
        src[r] = src[i];
    }
}

static double contrib(int xi, int yi, double dx, double dy) {
    double a = 2.0 - dx * dx - dy * dy;
    if (a <= 0) return 0.0;
    int g = perm[(perm[xi & 255] + yi) & 255] & 14;
    a *= a;
    return a * a * (GRAD[g] * dx + GRAD[g + 1] * dy);
}

static double noise2(double x, double y) {
    double so = (x + y) * STRETCH;
    double xs = x + so, ys = y + so;
    int xb = floor_i(xs), yb = floor_i(ys);
    double sq = (xb + yb) * SQUISH;
    double dx0 = x - (xb + sq), dy0 = y - (yb + sq);
    double fx = xs - xb, fy = ys - yb, sum = fx + fy;
    double v = 0;
    v += contrib(xb + 1, yb, dx0 - 1 - SQUISH, dy0 - 0 - SQUISH);
    v += contrib(xb, yb + 1, dx0 - 0 - SQUISH, dy0 - 1 - SQUISH);
    int ex, ey;
    double edx, edy;
    if (sum <= 1) {
        double z = 1 - sum;
        if (z > fx || z > fy) {
            if (fx > fy) { ex = xb + 1; ey = yb - 1; edx = dx0 - 1; edy = dy0 + 1; }
            else { ex = xb - 1; ey = yb + 1; edx = dx0 + 1; edy = dy0 - 1; }
        } else {
            ex = xb + 1; ey = yb + 1;
            edx = dx0 - 1 - 2 * SQUISH; edy = dy0 - 1 - 2 * SQUISH;
        }
    } else {
        double z = 2 - sum;
        if (z < fx || z < fy) {
            if (fx > fy) { ex = xb + 2; ey = yb; edx = dx0 - 2 - 2 * SQUISH; edy = dy0 - 2 * SQUISH; }
            else { ex = xb; ey = yb + 2; edx = dx0 - 2 * SQUISH; edy = dy0 - 2 - 2 * SQUISH; }
        } else {
            ex = xb; ey = yb; edx = dx0; edy = dy0;
        }
        xb += 1; yb += 1;
        dx0 = dx0 - 1 - 2 * SQUISH;
        dy0 = dy0 - 1 - 2 * SQUISH;
    }
    v += contrib(xb, yb, dx0, dy0);
    v += contrib(ex, ey, edx, edy);
    return v / NORM;
}

int main(int argc, char **argv) {
    int passes = argc > 1 ? atoi(argv[1]) : 1;
    double total = 0.0;
    for (int p = 0; p < passes; p++) {
        seed_perm(p);
        for (int y = 0; y < 1024; y++)
            for (int x = 0; x < 1024; x++)
                total += noise2(x / 64.0, y / 64.0);
    }
    printf("%.6f\n", total);
    return 0;
}

/* AI-authored strict binary64 PBM oracle for the local Game Mandelbrot.
 * Compile without fast math or floating-point contraction. */
#include <errno.h>
#include <fenv.h>
#include <float.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

/* Zero means the point stayed inside for the chosen escape-test order. */
static unsigned count_updates(double x, double y, int precheck) {
    double re = 0.0;
    double im = 0.0;
    double abs2 = 0.0;
    for (unsigned step = 1; step <= 50; ++step) {
        if (precheck && abs2 > 4.0) return step - 1;
        double xx = re * re;
        double yy = im * im;
        double xy = re * im;
        re = (xx - yy) + x;
        im = (xy + xy) + y;
        abs2 = re * re + im * im;
        if (!precheck && abs2 > 4.0) return step;
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fputs("usage: game-mandelbrot-oracle WIDTH (1..1600)\n", stderr);
        return 2;
    }
    if (FLT_RADIX != 2 || DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024 ||
        FLT_EVAL_METHOD != 0 || fegetround() != FE_TONEAREST) {
        fputs("require binary64 evaluation with nearest rounding\n", stderr);
        return 2;
    }
    char *end;
    errno = 0;
    long width = strtol(argv[1], &end, 10);
    if (errno == ERANGE || end == argv[1] || *end != '\0' ||
        width < 1 || width > 1600) {
        fputs("expected an integer width from 1 to 1600\n", stderr);
        return 2;
    }
    int n = (int)width;
    size_t pitch = ((size_t)n + 7) / 8;
    unsigned char *image = calloc((size_t)n, pitch);
    if (!image) {
        fputs("could not allocate PBM payload\n", stderr);
        return 2;
    }

    uint64_t inside = 0;
    uint64_t updates = 0;
    uint64_t last_escape = 0;
    uint64_t precheck_diff = 0;
    for (int y = 0; y < n; ++y) {
        double im = (double)(2 * y) / (double)n - 1.0;
        for (int x = 0; x < n; ++x) {
            double re = (double)(2 * x) / (double)n - 1.5;
            unsigned stop = count_updates(re, im, 0);
            if (stop == 0) {
                image[(size_t)y * pitch + (size_t)x / 8] |=
                    (unsigned char)(128u >> (x % 8));
                ++inside;
            } else if (stop == 50) {
                ++last_escape;
            }
            updates += stop ? stop : 50;
            if (n <= 200)
                precheck_diff += (stop == 0) != (count_updates(re, im, 1) == 0);
        }
    }
    if (n <= 200 && precheck_diff != last_escape) {
        fputs("precheck pixel difference does not match last-update escapes\n", stderr);
        free(image);
        return 2;
    }

    if (printf("P4\n%d %d\n", n, n) < 0 ||
        fwrite(image, pitch, (size_t)n, stdout) != (size_t)n ||
        fflush(stdout) == EOF) {
        fputs("could not write PBM output\n", stderr);
        free(image);
        return 2;
    }
    free(image);

    uint64_t pixels = (uint64_t)n * (uint64_t)n;
    if (fprintf(stderr, "pixels %" PRIu64 " inside %" PRIu64
                        " updates %" PRIu64 " last-escape %" PRIu64 "\n",
                pixels, inside, updates, last_escape) < 0 ||
        (n <= 200 && fprintf(stderr, "precheck-pixel-diff %" PRIu64 "\n",
                             precheck_diff) < 0) ||
        fflush(stderr) == EOF) {
        return 2;
    }
    return 0;
}

/* AI-authored C99 buffer contract and randomized locale comparison. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <locale.h>
#ifdef __APPLE__
#include <xlocale.h>
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int bender_number_snprintf(char *, size_t, const char *, double);
static locale_t c_locale;
static uint64_t state = 0x497e5128ab13ULL;
static uint64_t random64(void) {
    state ^= state << 13; state ^= state >> 7; state ^= state << 17;
    return state;
}
static int check(const char *fmt, double x, size_t n) {
    char expected[1024], actual[1024], full[1024];
#if defined(__APPLE__) || defined(__FreeBSD__)
    int want = snprintf_l(full, sizeof(full), c_locale, fmt, x);
#else
    locale_t previous = uselocale(c_locale);
    int want = snprintf(full, sizeof(full), fmt, x);
    uselocale(previous);
#endif
    if (want < 0 || want >= (int) sizeof(full) || n > sizeof(actual)) return 1;
    memset(expected, 0xa5, sizeof(expected)); memset(actual, 0xa5, sizeof(actual));
    if (n) { size_t k = (size_t)want < n - 1 ? (size_t)want : n - 1; memcpy(expected, full, k); expected[k] = 0; }
    int got = bender_number_snprintf(actual, n, fmt, x);
    if (got != want || memcmp(expected, actual, sizeof(actual))) {
        fprintf(stderr, "mismatch fmt=%s size=%zu got=%d want=%d\n", fmt, n, got, want); return 1;
    }
    return 0;
}
int main(void) {
    c_locale = newlocale(LC_NUMERIC_MASK, "C", NULL);
    if (!c_locale) return 1;
    const char *locales[] = {"de_DE.UTF-8", "fa_IR.UTF-8"};
    const char *formats[] = {"%.99f", "%g", "%+025.8f", "%-30.8e", "%#32.13a", "%020.4g", "%.0f"};
    double values[] = {1e154, 0.1, -0.0, -123.456, 1e-200, 1e30};
    for (size_t l = 0; l < 2; l++) {
        if (!setlocale(LC_NUMERIC, locales[l])) { fprintf(stderr, "missing locale %s\n", locales[l]); return 1; }
        for (size_t f = 0; f < sizeof(formats)/sizeof(*formats); f++)
            for (size_t v = 0; v < sizeof(values)/sizeof(*values); v++) {
                int n = bender_number_snprintf(NULL, 0, formats[f], values[v]);
                if (n < 0 || n >= 1024) return 1;
                for (int s = 0; s <= n + 1; s++) if (check(formats[f], values[v], (size_t)s)) return 1;
            }
        for (int i = 0; i < 100000; i++) {
            uint64_t bits = random64(); double x; memcpy(&x, &bits, sizeof(x));
            const char *fmt = formats[random64() % (sizeof(formats)/sizeof(*formats))];
            int n = bender_number_snprintf(NULL, 0, fmt, x);
            if (n < 0 || n >= 1024) return 1;
            if (check(fmt, x, random64() % ((size_t)n + 2))) return 1;
        }
        printf("%s: boundary sweep and 100000 random pairs passed\n", locales[l]);
    }
    return 0;
}

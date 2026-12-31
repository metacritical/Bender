/* Strict peers for the numeric grid and the integer recurrence.
 * AI-authored by OpenAI GPT-6.3 Astra. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static __attribute__((noinline)) unsigned mandel_iter(double cr, double ci) {
    double zr = 0, zi = 0;
    unsigned i = 0;
    while (i < 255 && zr * zr + zi * zi < 4.0) {
        double t = (zr * zr - zi * zi) + cr;
        zi = 2.0 * (zr * zi) + ci;
        zr = t;
        i++;
    }
    return i;
}

static __attribute__((noinline)) unsigned cpu_run(unsigned n) {
    uint64_t x = 1;
    for (unsigned i = 0; i < n; i++) x = (x * 16807) % 2147483647;
    return (unsigned)x;
}

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    unsigned n = (unsigned)strtoul(argv[2], NULL, 10);
    if (!strcmp(argv[1], "cpu")) {
        printf("%u\n", cpu_run(n));
    } else if (!strcmp(argv[1], "grid") && n <= 4096) {
        uint64_t total = 0;
        for (unsigned y = 0; y < n; y++)
            for (unsigned x = 0; x < n; x++)
                total += mandel_iter(x / 40.0 - 2.0, y / 40.0 - 1.5);
        printf("%llu\n", (unsigned long long)total);
    } else return 2;
    return 0;
}

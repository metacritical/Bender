/* AI-authored driver; stock C parse_int below. */
#include <stdint.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
long parse_int(const char *s, long base) {
    long n = 0;
    for (; *s; ++s) {
        char c = *s;
        long d = 0;
        if (c >= '0' && c <= '9') d = c-'0';
        else if (c >= 'A' && c <= 'Z') d = c-'A' + (int) 10;
        else if (c >= 'a' && c <= 'z') d = c-'a' + (int) 10;
        else exit(-1);

        if (base <= d) exit(-1);
        n = n*base + d;
    }
    return n;
}
__attribute__((noinline)) static uint64_t round_trip(const uint32_t *values, size_t count) {
    uint64_t total = 0;
    for (size_t i = 0; i < count; ++i) {
        uint32_t n = values[i];
        char s[11];
        int width = sprintf(s, "%x", n);
        if (width < 1) exit(3);
        uint32_t m = (uint32_t)parse_int(s, 16);
        if (m != n) exit(3);
        total += (i + 1) * (uint64_t)m + (uint64_t)width;
    }
    return total;
}
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    FILE *in = fopen(argv[1], "r");
    if (!in) return 2;
    uint32_t values[1000];
    size_t count = 0;
    uint32_t n;
    int rc;
    while ((rc = fscanf(in, "%" SCNu32, &n)) == 1) {
        if (count == 1000) return 2;
        values[count++] = n;
    }
    if (rc != EOF || ferror(in) || fclose(in)) return 2;
    uint64_t warm = round_trip(values, count);
    uint64_t measured = round_trip(values, count);
    if (warm != measured) return 3;
    printf("%zu %" PRIu64 "\n", count, measured);
    return fflush(stdout) != 0;
}

/* AI-authored standalone C baseline for bench/wpo_join_live.ben. */
#define _POSIX_C_SOURCE 200809L

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

enum { PAIRS = 10000, CALLS = 2 * PAIRS, BLOCKS = 12 };

typedef struct {
    bool flag;
    double x;
    double y;
} JoinInput;

typedef double (*JoinLeaf)(bool, double, double);

static __attribute__((__noinline__)) double pair_join(bool flag, double x, double y) {
    double first;
    double second;
    if (flag) {
        first = x + 1.0;
        second = y * 2.0;
    } else {
        first = x - 1.0;
        second = y * 3.0;
    }
    return first - second;
}

/* One opaque target load per pass prevents specialization to the preconstructed
 * inputs and keeps the calls in the loop without a volatile load per input. */
static JoinLeaf volatile leaf_target = pair_join;

static void verify_results(const JoinInput inputs[CALLS]) {
    JoinLeaf invoke = leaf_target;
    for (int i = 0; i < PAIRS; ++i) {
        JoinInput when_true = inputs[2 * i];
        JoinInput when_false = inputs[2 * i + 1];
        double true_result = invoke(when_true.flag, when_true.x, when_true.y);
        double false_result = invoke(when_false.flag, when_false.x, when_false.y);
        if (true_result != 5.0 + 3.0 * i || false_result != 1.0 + i) {
            fprintf(stderr, "wpo_join_control: pair %d: true=%.17g, false=%.17g\n",
                    i, true_result, false_result);
            exit(EXIT_FAILURE);
        }
    }
}

static double run_batch(const JoinInput inputs[CALLS], JoinLeaf invoke) {
    double checksum = 0.0;
    for (int i = 0; i < CALLS; ++i) {
        JoinInput input = inputs[i];
        checksum += invoke(input.flag, input.x, input.y);
    }
    return checksum;
}

static uint64_t monotonic_ns(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        perror("wpo_join_control: clock_gettime");
        exit(EXIT_FAILURE);
    }
    return (uint64_t)now.tv_sec * UINT64_C(1000000000) + (uint64_t)now.tv_nsec;
}

int main(void) {
    static JoinInput inputs[CALLS];
    for (int i = 0; i < PAIRS; ++i) {
        double x = 8.0 + 7.0 * i;
        double y = 2.0 + 2.0 * i;
        inputs[2 * i] = (JoinInput){true, x, y};
        inputs[2 * i + 1] = (JoinInput){false, x, y};
    }

    /* Sum 6 + 4i over all pairs. All intermediate results are exact in double. */
    const double expected_checksum = 2.0 * PAIRS * (PAIRS + 2);
    verify_results(inputs);
    double warmup = run_batch(inputs, leaf_target);
    if (warmup != expected_checksum) {
        fprintf(stderr, "wpo_join_control: warmup checksum %.17g, expected %.0f\n",
                warmup, expected_checksum);
        return EXIT_FAILURE;
    }

    uint64_t elapsed[BLOCKS];
    for (int block = 0; block < BLOCKS; ++block) {
        JoinLeaf invoke = leaf_target;
        uint64_t start = monotonic_ns();
        double checksum = run_batch(inputs, invoke);
        elapsed[block] = monotonic_ns() - start;
        if (checksum != expected_checksum) {
            fprintf(stderr, "wpo_join_control: block %d: checksum %.17g, expected %.0f\n",
                    block, checksum, expected_checksum);
            return EXIT_FAILURE;
        }
    }

    puts("block,calls,checksum,c_ms");
    for (int block = 0; block < BLOCKS; ++block)
        printf("%d,%d,%.0f,%.6f\n", block, CALLS, expected_checksum, (double)elapsed[block] / 1e6);
    if (fflush(stdout) == EOF || ferror(stdout)) {
        fputs("wpo_join_control: cannot write benchmark CSV\n", stderr);
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

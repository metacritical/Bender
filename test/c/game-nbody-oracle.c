/* AI-authored strict arithmetic reference for the local Game N-body workload.
 * Compile without fast math or floating-point contraction. */
#include <errno.h>
#include <fenv.h>
#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum { BODY_COUNT = 5, PAIR_COUNT = 10, MAX_STEPS = 5000000 };

typedef struct {
    double position[3];
    double velocity[3];
    double mass;
} Body;

static const Body initial[BODY_COUNT] = {
    {{0, 0, 0}, {0, 0, 0}, 1},
    {{4.8414314424647209, -1.16032004402742839, -0.103622044471123109},
     {1.66007664274403694e-3, 7.69901118419740425e-3, -6.90460016972063023e-5},
     9.54791938424326609e-4},
    {{8.34336671824457987, 4.12479856412430479, -0.403523417114321381},
     {-2.76742510726862411e-3, 4.99852801234917238e-3, 2.30417297573763929e-5},
     2.85885980666130812e-4},
    {{12.894369562139131, -15.1111514016986312, -0.223307578892655734},
     {2.96460137564761618e-3, 2.37847173959480950e-3, -2.96589568540237556e-5},
     4.36624404335156298e-5},
    {{15.3796971148509165, -25.9193146099879641, 0.179258772950371181},
     {2.68067772490389322e-3, 1.62824170038242295e-3, -9.51592254519715870e-5},
     5.15138902046611451e-5},
};

static const unsigned pairs[PAIR_COUNT][2] = {
    {0, 1}, {0, 2}, {0, 3}, {0, 4}, {1, 2},
    {1, 3}, {1, 4}, {2, 3}, {2, 4}, {3, 4},
};

static double squared_distance(const Body *a, const Body *b, double delta[3]) {
    double sum = 0.0;
    for (unsigned k = 0; k < 3; ++k) {
        delta[k] = a->position[k] - b->position[k];
        sum += delta[k] * delta[k];
    }
    return sum;
}

static double energy(const Body bodies[BODY_COUNT]) {
    double total = 0.0;
    for (unsigned i = 0; i < BODY_COUNT; ++i) {
        double velocity_squared = 0.0;
        for (unsigned k = 0; k < 3; ++k)
            velocity_squared += bodies[i].velocity[k] * bodies[i].velocity[k];
        total += (0.5 * bodies[i].mass) * velocity_squared;
        for (unsigned j = i + 1; j < BODY_COUNT; ++j) {
            double delta[3];
            total -= (bodies[i].mass * bodies[j].mass) /
                     sqrt(squared_distance(&bodies[i], &bodies[j], delta));
        }
    }
    return total;
}

static void initialize(Body bodies[BODY_COUNT]) {
    const double pi = 3.141592653589793;
    const double solar_mass = (4.0 * pi) * pi;
    for (unsigned i = 0; i < BODY_COUNT; ++i) {
        bodies[i] = initial[i];
        bodies[i].mass *= solar_mass;
        for (unsigned k = 0; k < 3; ++k)
            bodies[i].velocity[k] *= 365.24;
    }
    for (unsigned k = 0; k < 3; ++k) {
        double momentum = 0.0;
        for (unsigned i = 0; i < BODY_COUNT; ++i)
            momentum += bodies[i].velocity[k] * bodies[i].mass;
        bodies[0].velocity[k] = -(momentum / solar_mass);
    }
}

static uint64_t advance(Body bodies[BODY_COUNT], long steps) {
    const double dt = 0.01;
    uint64_t seen = 0;
    for (long step = 0; step < steps; ++step) {
        for (unsigned p = 0; p < PAIR_COUNT; ++p) {
            Body *a = &bodies[pairs[p][0]];
            Body *b = &bodies[pairs[p][1]];
            double delta[3];
            double distance_squared = squared_distance(a, b, delta);
            double magnitude = dt / (distance_squared * sqrt(distance_squared));
            for (unsigned k = 0; k < 3; ++k) {
                a->velocity[k] -= (delta[k] * b->mass) * magnitude;
                b->velocity[k] += (delta[k] * a->mass) * magnitude;
            }
            ++seen;
        }
        for (unsigned i = 0; i < BODY_COUNT; ++i)
            for (unsigned k = 0; k < 3; ++k)
                bodies[i].position[k] += dt * bodies[i].velocity[k];
    }
    return seen;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fputs("usage: game-nbody-oracle STEPS (0..5000000)\n", stderr);
        return 2;
    }
    if (FLT_RADIX != 2 || DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024 ||
        FLT_EVAL_METHOD != 0 || fegetround() != FE_TONEAREST) {
        fputs("require binary64 evaluation with nearest rounding\n", stderr);
        return 2;
    }

    char *end;
    errno = 0;
    long steps = strtol(argv[1], &end, 10);
    if (errno == ERANGE || end == argv[1] || *end != '\0' ||
        steps < 0 || steps > MAX_STEPS) {
        fputs("expected an integer step count from 0 to 5000000\n", stderr);
        return 2;
    }

    Body bodies[BODY_COUNT];
    initialize(bodies);
    double before = energy(bodies);
    if (!isfinite(before)) {
        fputs("nonfinite initial energy\n", stderr);
        return 2;
    }
    uint64_t seen = advance(bodies, steps);
    if (seen != (uint64_t)steps * PAIR_COUNT) {
        fputs("unexpected pair count\n", stderr);
        return 2;
    }
    double after = energy(bodies);
    if (!isfinite(after)) {
        fputs("nonfinite final energy\n", stderr);
        return 2;
    }

    printf("%.9f\n%.9f\n", before, after);
    fprintf(stderr, "oracle %ld %" PRIu64 " %a %a\n", steps, seen, before, after);
    return 0;
}

/* AI-authored opt-in small-matrix library for the Bender microbenchmark port.
 * Build against the same checkout/configuration as the Bender host. */
#include <bender.h>
#include "tvec_layout.h"
#include <float.h>

extern BENDER_API const BenderAbstractType bender_tvec_type;

enum { MATRIX_SIDE = 20, MATRIX_ORIGINAL_CHUNK = 128 };
#if defined(SMALL_MATRIX_COARSE_SENSITIVITY) && !defined(SMALL_MATRIX_AMORTIZE)
#error "coarse charges are a separate, never-scored amortization diagnostic"
#endif
#if defined(SMALL_MATRIX_AMORTIZE) && (defined(SMALL_MATRIX_TILE) || defined(SMALL_MATRIX_NOMETER))
#error "this comparison changes scalar call/reservation boundaries only"
#endif
enum { MATRIX_CHUNK = MATRIX_ORIGINAL_CHUNK }; /* Unchanged tile experiment. */

#include "small_diag_probe.h"
#include "small_crossings_probe.h"

static int matrix_side(const Bender *argv, int slot) {
    int n = bender_getinteger(argv, slot);
    if (n < 1 || n > MATRIX_SIDE) bender_panic("small-matrix: side must be in [1, 20]");
    return n;
}

static BenderTVec *matrix_vector(const Bender *argv, int slot, int count) {
    BenderTVec *v = bender_getabstract(argv, slot, &bender_tvec_type);
    if (v->kind != TV_F64 || v->length != count)
        bender_panic("small-matrix: expected an exact-size f64 tvec");
    return v;
}

/* Multiplication and addition each round to binary64. The module build
 * disables FP contraction and reassociation; force stores on excess-
 * precision targets (e.g. x87) as well. */
static inline double matrix_add_product(double sum, double a, double b) {
#if FLT_EVAL_METHOD == 0
    return sum + a * b;
#else
    volatile double product = a * b;
    volatile double next = sum + product;
    return next;
#endif
}

#ifdef SMALL_MATRIX_TILE
#include "small_tile_kernel.h"
#else
/* The original per-cell reservation also serves hosts lacking a poll view. */
static int matrix_step_original(double *c, const double *a, const double *b,
                                int n, int inner, int gram, int pos) {
    int end = n * n * inner;
    if (end - pos > MATRIX_ORIGINAL_CHUNK) end = pos + MATRIX_ORIGINAL_CHUNK;
    while (pos < end) {
        int cell = pos / inner;
        int k = pos % inner;
        int count = inner - k;
        if (count > end - pos) count = end - pos;
        CROSS_BEGIN();
        while (count && !MATRIX_ROOM(bender_native_poll_room(count))) count /= 2;
        if (!count) {
            CROSS_PAUSE();
            break;
        }
        bender_native_poll_consume(count);
        CROSS_PAUSE();
        MATRIX_RESERVE(count, count);
        CROSS_CELL(count);
        int i = cell / n, j = cell % n;
        double sum = k ? c[cell] : 0.0;
        if (gram) {
            for (int stop = k + count; k < stop; ++k)
                sum = matrix_add_product(sum, a[k * n + i], a[k * n + j]);
        } else {
            for (int stop = k + count; k < stop; ++k)
                sum = matrix_add_product(sum, a[i * n + k], b[k * n + j]);
        }
        c[cell] = sum;
        pos += count;
    }
    return pos;
}
#ifdef SMALL_MATRIX_AMORTIZE
#include "small_amortized_kernel.h"
#else
#define matrix_step matrix_step_original
#endif
#endif

static Bender matrix_call(int32_t argc, Bender *argv, int gram) {
    MATRIX_BEGIN();
    bender_fixarity(argc, 5);
    int n = matrix_side(argv, 3);
    int inner = gram ? matrix_side(argv, 2) : n;
    int pos = bender_getinteger(argv, 4);
    if (pos < 0 || pos > n * n * inner) bender_panic("small-matrix: invalid product cursor");
    BenderTVec *c = matrix_vector(argv, 0, n * n);
    BenderTVec *a = matrix_vector(argv, 1, inner * n);
    BenderTVec *b = gram ? a : matrix_vector(argv, 2, n * n);
    if (c->block == a->block || c->block == b->block)
        bender_panic("small-matrix: destination must not alias an input");
    int next = matrix_step(c->data, a->data, b->data, n, inner, gram, pos);
    MATRIX_END(next - pos);
    return bender_wrap_integer(next);
}

static Bender gram_step(int32_t argc, Bender *argv) {
    return matrix_call(argc, argv, 1);
}

static Bender matmul_step(int32_t argc, Bender *argv) {
    return matrix_call(argc, argv, 0);
}

BENDER_MODULE_ENTRY(BenderTable *env) {
    static const BenderReg cfuns[] = {
        {"gram-step!", gram_step, "(gram-step! dst src rows cols cursor)"},
        {"matmul-step!", matmul_step, "(matmul-step! dst left right side cursor)"},
#ifdef SMALL_MATRIX_PROBE
        {"diagnostics", matrix_diagnostics, "(diagnostics reset?)"},
#endif
#ifdef SMALL_MATRIX_CROSSINGS_PROBE
        {"crossings", matrix_crossings, "(crossings reset?)"},
#endif
#ifdef SMALL_MATRIX_TEST_ASYNC
        {"test-async-settlement", matrix_check_async_settlement, "(test-async-settlement)"},
#endif
        {NULL, NULL, NULL}
    };
    bender_cfuns(env, "micro-small-matrix", cfuns);
}

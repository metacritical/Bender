/* AI-authored opt-in scalar call/reservation amortization; no runtime edits. */
#include <bender-native-poll.h>

/* One grant per call. Default quantum 200 hits the remaining-1 clamp
 * instead of this cap. The cap also bounds calls with quanta disabled. */
enum { MATRIX_AMORTIZED_CHUNK = 1024, MATRIX_AMORTIZED_RESERVATION = 1024 };
#ifdef SMALL_MATRIX_COARSE_SENSITIVITY
enum { MATRIX_PRODUCTS_PER_CREDIT = 64 }; /* NEVER SCORED */
#else
enum { MATRIX_PRODUCTS_PER_CREDIT = 1 };
#endif

static inline int matrix_credits(int n) {
    return (n + MATRIX_PRODUCTS_PER_CREDIT - 1) / MATRIX_PRODUCTS_PER_CREDIT;
}

#ifdef SMALL_MATRIX_TEST_ASYNC
static BENDER_THREAD_LOCAL int matrix_test_interrupt_after_slice;
#define MATRIX_TEST_SLICE() do { \
    if (matrix_test_interrupt_after_slice) { \
        matrix_test_interrupt_after_slice = 0; \
        bender_interpreter_interrupt(NULL); \
    } \
} while (0)
#else
#define MATRIX_TEST_SLICE() ((void)0)
#endif

static int matrix_step(double *c, const double *a, const double *b,
                       int n, int inner, int gram, int pos) {
    BenderNativePollView view = {0};
    if (!bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION, sizeof(view), &view))
        return matrix_step_original(c, a, b, n, inner, gram, pos);

    CROSS_BEGIN();
    int want = n * n * inner - pos;
    if (want > MATRIX_AMORTIZED_CHUNK) want = MATRIX_AMORTIZED_CHUNK;
    if (want > MATRIX_AMORTIZED_RESERVATION) want = MATRIX_AMORTIZED_RESERVATION;
    if (*view.quantum) {
        int remaining = *view.remaining;
        int room = remaining > 1 ? remaining - 1 : 0;
        if (room < matrix_credits(want))
            want = room * MATRIX_PRODUCTS_PER_CREDIT;
    }
    int ok = want && MATRIX_ROOM(bender_native_poll_room_visible(&view, matrix_credits(want)));
    CROSS_PAUSE();
    if (!ok) return pos;

    int start = pos, end = pos + want;
    /* Decode the resumable flat cursor once per grant. Every non-final
     * slice below finishes one cell, including a resumed partial cell. */
    int cell = pos / inner, k = pos % inner;
    int i = cell / n, j = cell % n;
    do {
        int count = inner - k;
        if (count > end - pos) count = end - pos;
        CROSS_CELL(count);
        /* Same scalar arithmetic, addressing and cell order as the original. */
        double sum = k ? c[cell] : 0.0;
        if (gram) {
            for (int stop = k + count; k < stop; ++k)
                sum = matrix_add_product(sum, a[k * n + i], a[k * n + j]);
        } else {
            for (int stop = k + count; k < stop; ++k)
                sum = matrix_add_product(sum, a[i * n + k], b[k * n + j]);
        }
        c[cell++] = sum;
        if (++j == n) { j = 0; ++i; }
        k = 0;
        pos += count;
        MATRIX_TEST_SLICE();
        /* Preserve the old <=20-product async interrupt check interval.
         * The budget is stable on this thread until settlement; n=0 checks
         * the pending-interrupt flag without a new grant or debit. */
    } while (pos < end && CROSS_ASYNC(bender_native_poll_room_visible(&view, 0)));

    /* Commit only the work actually done. In particular, an async interrupt
     * in a partially executed grant neither loses nor overcharges a credit. */
    CROSS_RESUME();
    int charged = matrix_credits(pos - start);
    bender_native_poll_consume_visible(&view, charged);
    CROSS_PAUSE();
    MATRIX_RESERVE(pos - start, charged);
    return pos;
}

#ifdef SMALL_MATRIX_TEST_ASYNC
/* Inject the real host interrupt flag at a deterministic slice boundary.
 * The test clears only its own request before returning to the interpreter. */
static Bender matrix_check_async_settlement(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 0);
    (void)argv;
    BenderNativePollView view = {0};
    if (!bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION, sizeof(view), &view) ||
            !*view.quantum || !bender_native_poll_room_visible(&view, 40))
        bender_panic("async fixture needs a normal VM quantum with at least 41 credits");
    double out[400], operand[400];
    for (int i = 0; i < 400; ++i) { out[i] = -1.0; operand[i] = 1.0; }
    int before = *view.remaining;
    matrix_test_interrupt_after_slice = 1;
    int next = matrix_step(out, operand, operand, 20, 20, 0, 0);
    int raised = !matrix_test_interrupt_after_slice;
    matrix_test_interrupt_after_slice = 0;
    if (raised) bender_interpreter_interrupt_handled(NULL);
    if (!raised || next != 20 || before - *view.remaining != 20 ||
            out[0] != 20.0 || out[1] != -1.0)
        bender_panic("interrupted partial grant failed its exact debit/publication check");
    before = *view.remaining;
    bender_interpreter_interrupt(NULL);
    int blocked = matrix_step(out, operand, operand, 20, 20, 0, next);
    bender_interpreter_interrupt_handled(NULL);
    if (blocked != next || *view.remaining != before || out[1] != -1.0)
        bender_panic("pending interrupt at entry must not commit work or credits");
    return bender_wrap_integer(next);
}
#endif

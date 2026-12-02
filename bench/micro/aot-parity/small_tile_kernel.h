/* AI-authored diagnostic tile kernel, included only by opt-in builds of small.c. */
#include <bender-native-poll.h>
#include <string.h>

enum { MATRIX_TILE = 4, MATRIX_RESERVATION = 20 };

#ifdef SMALL_MATRIX_SIMD
#if !(defined(__GNUC__) || defined(__clang__)) || FLT_EVAL_METHOD != 0
#error "SIMD diagnostic needs compiler vector types and binary64 evaluation"
#endif
typedef double MatrixPair __attribute__((vector_size(16)));
#endif

static inline int tile_min(int a, int b) { return a < b ? a : b; }

/* Runtime widths are 1..4, never an arbitrary divisor in a reservation. */
static inline int tile_quotient(int products, int width) {
    switch (width) {
        case 4: return products / 4;
        case 3: return products / 3;
        case 2: return products / 2;
        default: return products;
    }
}

/* Borrow the VM's existing invocation-local poll view where available. This
 * needs one interrupt/room check per reservation, even near a quantum edge;
 * the fallback uses the ordinary APIs. The scalar and SIMD tiles share it. */
static inline int tile_reserve(const BenderNativePollView *view, int want) {
    if (view->remaining) {
        if (*view->quantum) {
            int remaining = *view->remaining;
            want = tile_min(want, remaining > 1 ? remaining - 1 : 1);
        }
        if (!MATRIX_ROOM(bender_native_poll_room_visible(view, want))) return 0;
    } else {
        while (want && !MATRIX_ROOM(bender_native_poll_room(want))) want /= 2;
        if (!want) return 0;
    }
#ifndef SMALL_MATRIX_NOMETER
    bender_native_poll_consume_visible(view, want);
    MATRIX_RESERVE(want, want);
#else
    /* Never scored: deliberately changes quantum accounting, not async checks. */
    MATRIX_RESERVE(want, 0);
#endif
    return want;
}

static inline void tile_rows(double *dst, const double *a, const double *b,
                             int stride, int n, int width, int k, int rows) {
#ifdef SMALL_MATRIX_SIMD
    if (width == MATRIX_TILE) {
        MatrixPair lo = {0, 0}, hi = {0, 0};
        if (k) {
            memcpy(&lo, dst, sizeof(lo));
            memcpy(&hi, dst + 2, sizeof(hi));
        }
        a += k * stride;
        b += k * n;
        for (int i = 0; i < rows; ++i) {
            const double x = a[i * stride];
            const MatrixPair broadcast = {x, x};
            MatrixPair b0, b1;
            memcpy(&b0, b + i * n, sizeof(b0));
            memcpy(&b1, b + i * n + 2, sizeof(b1));
            lo = lo + broadcast * b0;
            hi = hi + broadcast * b1;
        }
        memcpy(dst, &lo, sizeof(lo));
        memcpy(dst + 2, &hi, sizeof(hi));
        return;
    }
#endif
    double sum[MATRIX_TILE];
    for (int j = 0; j < width; ++j) sum[j] = k ? dst[j] : 0.0;
    for (int stop = k + rows; k < stop; ++k) {
        double x = a[k * stride];
        for (int j = 0; j < width; ++j)
            sum[j] = matrix_add_product(sum[j], x, b[k * n + j]);
    }
    for (int j = 0; j < width; ++j) dst[j] = sum[j];
}

static int matrix_step(double *c, const double *a, const double *b,
                       int n, int inner, int gram, int pos) {
    const int row_products = n * inner;
    const int end = pos + tile_min(n * row_products - pos, MATRIX_CHUNK);
    if (pos == end) return pos;
    /* Decode the cursor once per C call, not once per destination cell.
     * Within a tile: increasing k, then contiguous columns at that k. */
    int row = pos / row_products, offset = pos % row_products;
    int col = (offset / (MATRIX_TILE * inner)) * MATRIX_TILE;
    offset -= col * inner;
    int width = tile_min(MATRIX_TILE, n - col);
    int k = tile_quotient(offset, width), lane = offset - k * width;
    const int a_stride = gram ? n : 1;
    BenderNativePollView view = {0};
    if (!bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION, sizeof(view), &view))
        view = (BenderNativePollView){0};

    while (pos < end) {
        int left = tile_reserve(&view, tile_min(end - pos, MATRIX_RESERVATION));
        if (!left) break;
        pos += left;
        do {
            double *dst = c + row * n + col;
            const double *left_base = a + (gram ? row : row * n);
            const double *right_base = b + col;
            if (lane || left < width) {
                int count = tile_min(left, width - lane);
                double x = left_base[k * a_stride];
                for (int stop = lane + count; lane < stop; ++lane)
                    dst[lane] = matrix_add_product(k ? dst[lane] : 0.0, x, right_base[k * n + lane]);
                left -= count;
                if (lane == width) { lane = 0; ++k; }
            } else {
                int rows = tile_min(tile_quotient(left, width), inner - k);
                tile_rows(dst, left_base, right_base, a_stride, n, width, k, rows);
                left -= rows * width;
                k += rows;
            }
            if (k == inner) {
                k = 0;
                col += width;
                if (col == n) { ++row; col = 0; }
                width = tile_min(MATRIX_TILE, n - col);
            }
        } while (left);
    }
    return pos;
}

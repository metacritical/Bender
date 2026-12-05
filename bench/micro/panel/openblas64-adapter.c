/* AI-authored adapter: exposes the LP64 cblas_dgemm signature Bender's perf.ben
 * binds, forwarding to the ILP64 OpenBLAS that Julia itself loads
 * (/opt/homebrew/Cellar/openblas64/0.3.34), so both arms run the same DGEMM. */
#include <stdint.h>
extern void cblas_dgemm64_(int order, int ta, int tb, int64_t m, int64_t n, int64_t k,
                           double alpha, const double *a, int64_t lda, const double *b,
                           int64_t ldb, double beta, double *c, int64_t ldc);
void cblas_dgemm(int order, int ta, int tb, int m, int n, int k, double alpha,
                 const double *a, int lda, const double *b, int ldb, double beta,
                 double *c, int ldc) {
    cblas_dgemm64_(order, ta, tb, m, n, k, alpha, a, lda, b, ldb, beta, c, ldc);
}

/* AI-authored benchmark adapter. The vendored Bender port passes CBLAS
 * dimensions as int. Widen them so it can call Julia's OpenBLAS library
 * unchanged. There is no allocation, copying or change in matrix demand. */
#include <cblas.h>

typedef char require_ilp64[sizeof(blasint) == 8 ? 1 : -1];

void cblas_dgemm(int order, int trans_a, int trans_b, int m, int n, int k,
                 double alpha, const double *a, int lda, const double *b, int ldb,
                 double beta, double *c, int ldc) {
    cblas_dgemm64_((CBLAS_ORDER)order, (CBLAS_TRANSPOSE)trans_a, (CBLAS_TRANSPOSE)trans_b,
                   m, n, k, alpha, a, lda, b, ldb, beta, c, ldc);
}

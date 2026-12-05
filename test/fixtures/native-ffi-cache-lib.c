/* AI-authored fixture library for test/suite-native-executor.sh: a 32-byte
 * struct argument, large enough for the native FFI alias wrapper's
 * decoded-struct cache (tools/callgraph-ffi-alias.ben). */
typedef struct { double a, b, c, d; } BenderCacheQuad;

double bender_test_quad_dot(BenderCacheQuad q, double k) {
    return q.a * 1.0 + q.b * 10.0 + q.c * 100.0 + q.d * 1000.0 + k;
}

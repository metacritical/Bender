/* AI-authored always-on, single-evaluation test checks. */
#ifndef BENDER_ALLOCATOR_POLICY_TEST_REQUIRE_H
#define BENDER_ALLOCATOR_POLICY_TEST_REQUIRE_H
#include <stdio.h>
#include <stdlib.h>
#define REQUIRE(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #expr); \
        exit(1); \
    } \
} while (0)
#endif

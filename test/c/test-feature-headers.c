/* AI-authored compile-only regression. From the repository root:
 * cc -std=c11 -Isrc/core -fsyntax-only test/c/test-feature-headers.c
 */
#include "bender-features.h"
#include <stdio.h> /* glibc's standard headers include <features.h>. */

#if defined(__linux__) && defined(__GLIBC__)
#include <sched.h>

/* Bender's feature macros must also reach glibc before it selects its API. */
_Static_assert(sizeof(&sched_getaffinity) > 0, "GNU affinity API must be visible");
#endif

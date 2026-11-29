/* AI-authored VM probes, sharing the authoritative conversion routines.
 * Included only by tvec.c, after tv_try_store. A failed probe never mutates.
 * The test-only compile switch removes all probes without a runtime branch. */
#ifdef BENDER_TEST_TVEC_SLOW
#define TV_FAST_DISABLED 1
#else
#define TV_FAST_DISABLED 0
#endif
static BenderTVec *tv_fast_receiver(Bender x) {
    if (TV_FAST_DISABLED || !bender_checkabstract(x, &tv_type)) return NULL;
    return bender_unwrap_abstract(x);
}
#include "tvec_index.h"
#define TV_INLINE_RECEIVER tv_fast_receiver
#include "tvec_inline.h"
int bender_tvec_fast_get(Bender x, Bender key, Bender *out) {
    return tv_inline_get(x, key, out);
}
int bender_tvec_fast_put(Bender x, Bender key, Bender value) {
    BenderTVec *v = tv_fast_receiver(x);
    int64_t i;
    if (!v || !tv_fast_index(v, key, &i)) return 0;
    /* Test-only mutation seam: deliberately lose the fractional-store check. */
#ifdef BENDER_TEST_TVEC_MUTANT
    if (v->kind < TV_F32 && bender_checktype(value, BENDER_NUMBER))
        value = bender_wrap_number(trunc(bender_unwrap_number(value)));
#endif
    return tv_try_store(v, i, value) == NULL;
}
int bender_tvec_fast_length(Bender x, Bender *out) {
    BenderTVec *v = tv_fast_receiver(x);
    if (!v) return 0;
    *out = bender_wrap_number((double)v->length);
    return 1;
}

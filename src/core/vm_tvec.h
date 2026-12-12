/* AI-authored VM typed-vector hooks. Misses (including all errors) retain
 * the original committed generic path and its error PC/message. No callback,
 * allocation, GC or stack relocation is possible on a successful probe. */
#ifndef BENDER_VM_TVEC_H
#define BENDER_VM_TVEC_H
#ifndef BENDER_AMALG
#include "tvec.h"
#include "record.h"
#endif
#define vm_tvec_read(DS, KEY, DEST) { \
    Bender tv_result_; \
    if (bender_checktype((DS), BENDER_ABSTRACT) && bender_tvec_fast_get((DS), (KEY), &tv_result_)) { \
        (DEST) = tv_result_; \
        vm_pcnext(); \
    } \
}
#define vm_tvec_write(DS, KEY, VALUE) { \
    if (bender_checktype((DS), BENDER_ABSTRACT) && bender_tvec_fast_put((DS), (KEY), (VALUE))) { \
        vm_commit(); \
        vm_checkgc_pcnext(); \
    } \
}
/* AI-authored (records step 7): the keyed sites (GET, IN, PUT) probe typed
 * vectors, then records (record_fast.c), with the same miss contract. The
 * integer-immediate sites keep the tvec-only probe: a record never has an
 * integer key. Same call shape as above, so run_vm's code size at these
 * sites does not change. */
#define vm_abstract_read(DS, KEY, DEST) { \
    Bender tv_result_; \
    if (bender_checktype((DS), BENDER_ABSTRACT) && bender_abstract_fast_get((DS), (KEY), &tv_result_)) { \
        (DEST) = tv_result_; \
        vm_pcnext(); \
    } \
}
#define vm_abstract_write(DS, KEY, VALUE) { \
    if (bender_checktype((DS), BENDER_ABSTRACT) && bender_abstract_fast_put((DS), (KEY), (VALUE))) { \
        vm_commit(); \
        vm_checkgc_pcnext(); \
    } \
}
#define vm_tvec_len(DS, DEST) { \
    Bender tv_result_; \
    if (bender_checktype((DS), BENDER_ABSTRACT) && bender_tvec_fast_length((DS), &tv_result_)) { \
        (DEST) = tv_result_; \
        vm_pcnext(); \
    } \
}
#endif

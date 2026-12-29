/* AI-authored runtime seam for the direct counted-loop vector update.
 * Keep layout, profile and barrier policy in the linked runtime. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#endif

#if defined(BENDER_JIT_LOOP_PROBE) && defined(__APPLE__) && defined(BENDER_DIRECT_ARM64) && defined(__clang__)
#ifndef BENDER_AMALG
#include "state.h"
#include "util.h"
#include "execmem.h"
#include "gc.h"
#include "gc_fast.h"
#include "native_registry_internal.h"
#include "tvec_layout.h"
#endif

extern BENDER_API const BenderAbstractType bender_tvec_type;
volatile BenderAtomicInt bender_jit_vector_update_enabled;

BENDER_API void bender_auto_jit_enable_vector_update(int (*owner)(BenderFuncDef *, Bender *)) {
#if BENDER_GC_PRESSURE_ORACLE
    (void)owner;
#else
    if (owner && bender_vm.auto_jit_entry == owner && bender_vm.auto_jit_loop &&
        bender_execmem_permitted())
        bender_atomic_store_release(&bender_jit_vector_update_enabled, 1);
#endif
}

/* The caller borrows one checked cell only until its next VM dispatch.
 * Both array backing layouts have the same Bender cells (never grow here).
 * A tvec must be its allocation's sole owner and use the canonical backing
 * address; borrowed or foreign storage may change outside this VM. */
BENDER_API void *bender_auto_jit_vector_update_cell(Bender receiver, unsigned index, unsigned *f32) {
#ifdef BENDER_NATIVE_EXECUTORS
    if (bender_native_work_counting) return NULL;
#endif
    if (index > 255) return NULL;
#if !BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE
    if (bender_checktype(receiver, BENDER_ARRAY)) {
        BenderArray *a = bender_unwrap_array(receiver);
        if (bender_gc_type(&a->gc) != BENDER_MEMORY_ARRAY ||
            !a->data || a->count <= (int32_t)index || a->capacity < a->count) return NULL;
        *f32 = 0;
        return a->data + index;
    }
#endif
    BenderTVec *v = bender_checkabstract(receiver, &bender_tvec_type);
    if (!v || (v->kind != TV_F64 && v->kind != TV_F32) || v->foreign_nan ||
        v->length <= (int64_t)index ||
        !v->data || !v->block || !v->block->base || v->block->refs != 1) return NULL;
    size_t width = tv_sizes[v->kind];
    uintptr_t base = (uintptr_t)v->block->base;
    if ((uintptr_t)v->data != ((base + 63u) & ~(uintptr_t)63u) ||
        v->block->bytes / width <= index) return NULL;
    *f32 = v->kind == TV_F32;
    return (char *)v->data + index * width;
}
#endif

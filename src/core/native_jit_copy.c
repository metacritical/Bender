/* AI-authored: a linked executor can explicitly lend a bounded, boxed
 * region to its image's copy compiler. No VM backedge policy is relaxed. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "fiber.h"
#include "execmem.h"
#include "native_frame.h"
#include "native_registry_internal.h"
#include <string.h>
#endif
#include <bender-native-poll.h>

#if defined(BENDER_JIT_LOOP_PROBE) && defined(__APPLE__) && defined(BENDER_DIRECT_ARM64) && defined(__clang__)
typedef int (*BenderLinkedCopy)(BenderFuncDef *, const uint32_t *, Bender *);
static BenderLinkedCopy linked_copy;

BENDER_API void bender_auto_jit_bind_copy(int (*owner)(BenderFuncDef *, Bender *),
                                         BenderLinkedCopy copy) {
    if (!owner || !copy || bender_vm.auto_jit_entry != owner ||
        !bender_vm.auto_jit_loop || !bender_execmem_permitted()) return;
    BenderLinkedCopy empty = NULL;
    __atomic_compare_exchange_n(&linked_copy, &empty, copy, 0, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
}
#ifdef BENDER_NATIVE_EXECUTORS
#define BENDER_LINKED_COPY_SUPPORTED
#endif
#endif

BENDER_API int bender_native_jit_copy(BenderFiber *f, BenderFuncDef *d, Bender *s, int32_t header) {
#ifdef BENDER_LINKED_COPY_SUPPORTED
    if (!bender_vm.auto_jit_loop || !bender_vm.auto_jit_entry || !bender_vm.native_gate ||
        bender_vm.native_stepping || bender_native_vm_gate_hook || bender_native_work_counting ||
        bender_vm.sandbox_flags || bender_vm.profile_table || bender_native_force_deopt ||
        !bender_execmem_permitted()) return 0;
    BenderLinkedCopy copy = __atomic_load_n(&linked_copy, __ATOMIC_ACQUIRE);
    if (!copy || !f || f != bender_vm.fiber || !f->data || f->frame < BENDER_FRAME_SIZE ||
        f->frame >= f->capacity || s != f->data + f->frame || !d || !d->native_code ||
        d->native_verified != d->native_code || d->native_verified_epoch != bender_vm.native_epoch ||
        !bender_stack_frame(s)->func || bender_stack_frame(s)->func->def != d ||
        d->slotcount <= 0 || d->slotcount > 64 || d->slotcount > f->capacity - f->frame ||
        d->slotcount != d->native_code->slotcount || d->bytecode_length != d->native_code->length ||
        !d->bytecode || header < 0 || d->bytecode_length <= 6 || header >= d->bytecode_length - 6)
        return 0;
    /* The header may be internal to the executor (absent from its VM entry
     * mask). Both the latch and fall-through must still belong to this def. */
    const uint32_t *w = d->bytecode + header;
    if (memcmp(w, d->native_code->words + header, 6 * sizeof(*w))) return 0;
    return copy(d, w, s);
#else
    (void)f; (void)d; (void)s; (void)header;
    return 0;
#endif
}

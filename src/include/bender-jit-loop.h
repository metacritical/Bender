/* AI-authored direct JIT experiment: called at a taken backedge target,
 * after its VM poll. No PC translation table or secondary IR. */
#ifndef BENDER_JIT_LOOP_H
#define BENDER_JIT_LOOP_H
/* Return 0 to refuse, a positive advance to redispatch, or (on the macOS
 * counted path) a negative offset for an original poll that already tripped. */
BENDER_API void bender_auto_jit_bind_loop(int (*)(BenderFuncDef *, Bender *),
                                         int (*)(const uint32_t *, unsigned, unsigned, Bender *));
static uint64_t aj_loop_entries, aj_loop_ops;
#ifdef BENDER_AUTO_JIT_MAC
#include <bender-jit-counted.h>
#include <bender-jit-indexed.h>

static int aj_vector_update_loop(const uint32_t *target, unsigned distance, unsigned slots, Bender *frame) {
    return aj_vector_update_shape(target, distance) ? aj_counted_loop(target, distance, slots, frame) : 0;
}
#endif
#ifdef AJ_HAS_FEEDBACK
static void aj_feedback_dump(void) {
    if (aj_reporting)
        fprintf(stderr, "jit-seeded: entries=%llu\n", (unsigned long long)AJ_READ(aj_seeded_entries));
    if (aj_reporting)
        fprintf(stderr, "jit-feedback: records=%u matches=%u rejected=%d\n",
                aj_feedback_count, AJ_READ(aj_feedback_uses), aj_feedback_rejected);
    if (!aj_feedback_training) return;
    _Static_assert(AJ_SITES + AJ_COUNTED_SITES + AJ_INDEXED_SITES <= AJ_PROFILE_MAX,
                   "size the feedback table for all published plans");
    flockfile(stderr);
    fprintf(stderr, "jit-profile: %s", aj_feedback_id);
    for (unsigned i = 0; i < AJ_SITES; ++i) {
        if (__atomic_load_n(aj_phase + i, __ATOMIC_ACQUIRE) != AJ_READY) continue;
        const AJPlan *p = aj_plans + i;
        aj_write_shape(p->loop, p->slots, p->arity, p->len, p->words);
    }
    for (unsigned i = 0; i < AJ_COUNTED_SITES; ++i) {
        if (__atomic_load_n(aj_counted_phase + i, __ATOMIC_ACQUIRE) != AJ_READY) continue;
        const AJCountedPlan *p = aj_counted_plans + i;
        aj_write_shape(2, p->slots, 0, p->distance, p->words);
    }
    for (unsigned i = 0; i < AJ_INDEXED_SITES; ++i) {
        if (__atomic_load_n(aj_indexed_phase + i, __ATOMIC_ACQUIRE) != AJ_READY) continue;
        const AJIndexedPlan *p = aj_indexed_plans + i;
        aj_write_shape(3, p->slots, 0, AJ_INDEXED_DISTANCE, p->words);
    }
    fputs(".\n", stderr);
    funlockfile(stderr);
}
#endif
static void aj_loop_report(void) {
    fprintf(stderr, "direct-loop: entries=%llu ops=%llu\n",
            (unsigned long long)AJ_READ(aj_loop_entries), (unsigned long long)AJ_READ(aj_loop_ops));
#ifdef BENDER_AUTO_JIT_MAC
    fprintf(stderr, "direct-counted: entries=%llu iterations=%llu\n",
            (unsigned long long)AJ_READ(aj_counted_entries),
            (unsigned long long)AJ_READ(aj_counted_iterations));
    fprintf(stderr, "direct-scalar: entries=%llu iterations=%llu\n",
            (unsigned long long)AJ_READ(aj_scalar_entries),
            (unsigned long long)AJ_READ(aj_scalar_iterations));
    fprintf(stderr, "direct-fill: entries=%llu iterations=%llu\n",
            (unsigned long long)AJ_READ(aj_fill_entries),
            (unsigned long long)AJ_READ(aj_fill_iterations));
    if (aj_indexed_enabled)
        fprintf(stderr, "direct-indexed: entries=%llu iterations=%llu\n",
                (unsigned long long)AJ_READ(aj_indexed_entries),
                (unsigned long long)AJ_READ(aj_indexed_iterations));
    if (aj_vector_update_enabled)
        fprintf(stderr, "direct-vector-update: entries=%llu iterations=%llu\n",
                (unsigned long long)AJ_READ(aj_vector_update_entries),
                (unsigned long long)AJ_READ(aj_vector_update_iterations));
    if (aj_array_copy_enabled)
        fprintf(stderr, "direct-copy: entries=%llu iterations=%llu\n",
                (unsigned long long)AJ_READ(aj_array_copy_entries),
                 (unsigned long long)AJ_READ(aj_array_copy_iterations));
    if (AJ_READ(aj_linked_copy_entries))
        fprintf(stderr, "direct-linked-copy: entries=%llu iterations=%llu\n",
                (unsigned long long)AJ_READ(aj_linked_copy_entries),
                (unsigned long long)AJ_READ(aj_linked_copy_iterations));
#endif
}
static __attribute__((noinline)) int aj_prepare_loop(const uint32_t *target, unsigned distance,
                                                     unsigned slots, Bender *frame, unsigned id) {
    /* Never cross the original latch. target[n] is still in the function
     * and is matched as part of the plan, but is always executed by the VM.
     * A breakpoint bit makes an opcode fail this full-byte match. */
    unsigned n = 0;
    while (n < distance && n < AJ_OPS) {
        switch (target[n] & 255u) {
            case JOP_ADD: case JOP_SUBTRACT: case JOP_MULTIPLY:
            case JOP_ADD_NUM: case JOP_SUBTRACT_NUM: case JOP_MULTIPLY_NUM:
            case JOP_ADD_IMMEDIATE: case JOP_SUBTRACT_IMMEDIATE: case JOP_MULTIPLY_IMMEDIATE:
                ++n;
                continue;
            default: break;
        }
        break;
    }
    return n >= 16 && aj_prepare(target, n, slots, slots, frame, NULL, id);
}
static int aj_loop(const uint32_t *target, unsigned distance, unsigned slots, Bender *frame) {
#ifdef BENDER_AUTO_JIT_MAC
    unsigned head = target[0] & 255u;
    if (distance == AJ_INDEXED_DISTANCE && head == JOP_LESS_THAN &&
        aj_indexed_enabled && (target[2] & 255u) == JOP_PUSH_2) {
        return aj_counted_head_exit(target, distance) && aj_counted_unit_step(target, distance) &&
               aj_counted_latch(target, distance) ? aj_indexed_loop(target, slots, frame) : 0;
    }
    if (distance >= 5 && (head == JOP_LESS_THAN || head == JOP_LESS_THAN_IMMEDIATE ||
                          head == JOP_GREATER_THAN_IMMEDIATE))
        return aj_counted_loop(target, distance, slots, frame);
    if (aj_capture_bound_enabled && head == JOP_LOAD_UPVALUE)
        return aj_counted_loop(target, distance, slots, frame);
#endif
    if (distance < 16 || slots > AJ_SLOTS) return 0;
    /* Select a slot without scanning the block. A collision can only cost
     * admission: the complete words and exit boundary must still match. */
    unsigned id = ((target[0] ^ target[AJ_MIN_OPS - 1]) * UINT32_C(2654435761)) >> 29;
    AJPlan *p = aj_plans + id;
    if (__atomic_load_n(&aj_phase[id], __ATOMIC_ACQUIRE) != AJ_READY) {
        if (!aj_prepare_loop(target, distance, slots, frame, id)) return 0;
    }
    /* All live-ins, including loop-carried temporaries, are checked as
     * boxed inputs, regardless of their entry types in earlier iterations. */
    if (!p->loop || p->len > distance || p->slots != slots ||
        memcmp(target, p->words, (p->len + 1) * sizeof(*target)) ||
        !aj_guard(p->inputs, frame, 1)) return 0;
    int completed = aj_execute(p, frame);
    if (completed && aj_reporting) {
        AJ_COUNT(aj_loop_entries);
        __atomic_fetch_add(&aj_loop_ops, (uint64_t)completed, __ATOMIC_RELAXED);
    }
    return completed;
}
#endif

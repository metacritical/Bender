/* AI-authored ARM64 strided integer-literal overwrite. No growth, barriers,
 * callbacks or collections occur in the admitted PUT path. */
#ifndef BENDER_JIT_FILL_LOOP_H
#define BENDER_JIT_FILL_LOOP_H

static int aj_fill_encode(AJCountedPlan *plan, const uint32_t *w, uint32_t *code) {
    if (plan->distance != 5) return 0;
    unsigned cond = (w[0] >> 8) & 255u, index = (w[0] >> 16) & 255u, bound = w[0] >> 24;
    unsigned literal = (w[2] >> 8) & 255u, receiver = (w[3] >> 8) & 255u;
    unsigned stride = w[4] >> 24;
    int unit = (w[4] & 255u) == JOP_ADD_IMMEDIATE;
    if ((w[0] & 255u) != JOP_LESS_THAN ||
        w[1] != (JOP_JUMP_IF_NOT | (cond << 8) | (5u << 16)) ||
        (w[2] & 255u) != JOP_LOAD_INTEGER ||
        w[3] != (JOP_PUT | (receiver << 8) | (index << 16) | (literal << 24)) ||
        (!unit && (w[4] & 255u) != JOP_ADD && (w[4] & 255u) != JOP_ADD_NUM) ||
        ((w[4] >> 8) & 65535u) != (index | (index << 8)) || (unit && stride != 1) ||
        w[5] != (JOP_JUMP | UINT32_C(0xfffffb00))) return 0;
    unsigned slots[] = {cond, index, bound, literal, receiver, stride};
    uint64_t used = 0;
    for (unsigned i = 0; i < (unit ? 5u : 6u); ++i) {
        unsigned s = slots[i];
        if (s >= plan->slots || (used & (UINT64_C(1) << s))) return 0;
        used |= UINT64_C(1) << s;
    }
    plan->condition = cond;
    plan->counter = index;
    plan->bound = bound;
    plan->receiver = receiver;
    plan->stride = unit ? AJ_COUNTED_SLOTS : stride;

    uint32_t *out = code;
    aj_counted_poll_view(&out);
    aj_counted_slot(&out, index, 0, 0);
    if (unit) aj_scalar_int(&out, 1, 1);
    else aj_counted_slot(&out, stride, 1, 0);
    unsigned imm = w[2] >> 16;
    *out++ = imm < 32768 ? 0x5280000eu | (imm << 5) :
             0x1280000eu | ((65535u - imm) << 5);            /* mov w14,#literal */
    *out++ = 0x1e6201c2u;                                   /* scvtf d2,w14 */
    uint32_t *start = out;
    *out++ = 0x1e790009u;                                   /* fcvtzu w9,d0 */
    *out++ = 0x34000064u;                                   /* cbz w4,buffer */
    *out++ = 0xfc295862u;                                   /* str d2,[x3,w9,uxtw #3] */
    *out++ = 0x14000002u;                                   /* b advance */
    *out++ = 0x3829486eu;                                   /* strb w14,[x3,w9,uxtw] */
    *out++ = 0x1e612800u;                                   /* fadd d0,d0,d1 */
    *out++ = 0x71000421u;                                   /* subs w1,w1,#1 */
    uint32_t *finished = out++;
    aj_counted_poll(&out, start);
    aj_counted_patch(finished, out, 0x54000000u);             /* b.eq */
    aj_counted_slot(&out, index, 0, 1);
    aj_counted_slot(&out, literal, 2, 1);
    *out++ = 0x2a0103e0u;                                   /* mov w0,w1 */
    *out++ = 0xd65f03c0u;                                   /* ret */
    return (int)(out - code);
}

/* Decode exact [0, INT32_MAX] without introducing FP exceptions on a
 * fractional or tagged refusal. Both zero signs are valid indices. */
static int aj_fill_index(Bender value) {
    uint64_t bits = value.u64;
    if (!(bits << 1)) return 0;
    if (bits < UINT64_C(0x3ff0000000000000) || bits >= UINT64_C(0x41e0000000000000)) return -1;
    unsigned shift = 1075u - (unsigned)(bits >> 52);
    if (bits & ((UINT64_C(1) << shift) - 1)) return -1;
    return (int)(((bits & UINT64_C(0x000fffffffffffff)) | UINT64_C(0x0010000000000000)) >> shift);
}

static unsigned aj_fill_trips(const AJCountedPlan *plan, const Bender *frame,
                              void **data, unsigned *array) {
    int lo = aj_fill_index(frame[plan->counter]), hi = aj_fill_index(frame[plan->bound]);
    int step = plan->stride == AJ_COUNTED_SLOTS ? 1 : aj_fill_index(frame[plan->stride]);
    /* VM PUT rejects indices >= INT32_MAX - 1 even without growth. */
    if (lo < 0 || hi <= lo || hi == INT32_MAX || step <= 0 || !aj_fp_default()) return 0;
    Bender receiver = frame[plan->receiver];
    if (bender_nanbox_checkauxtype(receiver, BENDER_BUFFER)) {
        BenderBuffer *buf = bender_unwrap_buffer(receiver);
        if (hi > buf->count || (buf->gc.flags & BENDER_BUFFER_FLAG_NO_REALLOC)) return 0;
        *data = buf->data;
        *array = 0;
    } else if (bender_nanbox_checkauxtype(receiver, BENDER_ARRAY)) {
        BenderArray *a = bender_unwrap_array(receiver);
        if (hi > a->count) return 0;
        *data = a->data;
        *array = 1;
    } else {
        return 0;
    }
    /* No instruction changes pressure: the receiver stays in a rooted
     * slot, the overwrite stores no GC references and cannot grow. If PUT
     * could collect, the VM must publish its PC and perform it itself. */
    if (bender_native_gc_due()) return 0;
    unsigned n = 1 + (unsigned)(hi - lo - 1) / (unsigned)step;
    return n < AJ_COUNTED_BATCH ? n : AJ_COUNTED_BATCH;
}
#endif

/* AI-authored ARM64 lowering of an immediate-index numeric update.
 * Included by bender-jit-counted.h; cached plans contain no heap pointers. */
#ifndef BENDER_JIT_VECTOR_UPDATE_H
#define BENDER_JIT_VECTOR_UPDATE_H

BENDER_API void bender_auto_jit_enable_vector_update(int (*)(BenderFuncDef *, Bender *));
BENDER_API void *bender_auto_jit_vector_update_cell(Bender receiver, unsigned index, unsigned *f32);

enum { AJ_VECTOR_UPDATE_DISTANCE = 6 };
static int aj_vector_update_enabled;
static uint64_t aj_vector_update_entries, aj_vector_update_iterations;

static int aj_vector_update_shape(const uint32_t *w, unsigned n) {
    return n == AJ_VECTOR_UPDATE_DISTANCE && (w[0] & 255u) == JOP_LESS_THAN &&
           ((w[2] & 255u) == JOP_IN_IMMEDIATE || (w[2] & 255u) == JOP_GET_INDEX) &&
           (w[4] & 255u) == JOP_PUT_INDEX;
}

static int aj_vector_update_encode(AJCountedPlan *p, const uint32_t *w, uint32_t *code) {
    unsigned n = p->distance;
    if (!aj_vector_update_shape(w, n)) return 0;
    unsigned cond = (w[0] >> 8) & 255u, counter = (w[0] >> 16) & 255u, bound = w[0] >> 24;
    unsigned load = (w[2] >> 8) & 255u, receiver = (w[2] >> 16) & 255u, index = w[2] >> 24;
    unsigned updated = (w[3] >> 8) & 255u, add = w[3] >> 24, stride = w[5] >> 24;
    if (w[1] != (JOP_JUMP_IF_NOT | (cond << 8) | (n << 16)) ||
        w[3] != (JOP_ADD_IMMEDIATE | (updated << 8) | (load << 16) | (add << 24)) ||
        w[4] != (JOP_PUT_INDEX | (receiver << 8) | (updated << 16) | (index << 24)) ||
        !stride || stride >= 128 ||
        w[5] != (JOP_ADD_IMMEDIATE | (counter << 8) | (counter << 16) | (stride << 24)) ||
        w[6] != (JOP_JUMP | ((0u - n) << 8))) return 0;

    /* The three invariant inputs have distinct homes from all scratch
     * writes. Scratch homes may overlap: the compiler can recycle the
     * condition or reuse the load slot for the result of the addition. */
    const unsigned slots[] = {receiver, counter, bound, cond, load, updated};
    uint64_t used = 0;
    for (unsigned i = 0; i < sizeof slots / sizeof *slots; ++i) {
        unsigned s = slots[i];
        if (s >= p->slots || (used & (UINT64_C(1) << s))) return 0;
        if (i < 3) used |= UINT64_C(1) << s;
    }
    p->condition = cond;
    p->counter = counter;
    p->bound = bound;
    p->receiver = receiver;
    p->stride = stride;
    p->load = load;
    p->updated = updated;
    p->index = index;

    /* x3 holds one checked cell for this invocation only. All slots
     * already belong to the current frame; no pushes or frame growth.
     * No call, allocation or callback can observe the cell mid-chunk.
     * The last VM latch is always left for the interpreter. */
    uint32_t *out = code;
    aj_counted_poll_view(&out);
    aj_counted_slot(&out, counter, 0, 0);
    aj_scalar_int(&out, 3, (add >= 128 ? 65280u : 0u) | add);
    aj_scalar_int(&out, 4, stride);
    *out++ = 0x35000064u;                                  /* cbnz w4, load_s */
    *out++ = 0xfd400061u;                                  /* ldr d1,[x3] */
    *out++ = 0x14000003u;                                  /* b start */
    *out++ = 0xbd400061u;                                  /* ldr s1,[x3] */
    *out++ = 0x1e22c021u;                                  /* fcvt d1,s1 */
    uint32_t *start = out;
    if (load != updated) *out++ = 0x1e604022u;              /* fmov d2,d1 (last load) */
    aj_math(&out, AJ_ADD, 1, 1, 3, 0);
    aj_math(&out, AJ_ADD, 0, 0, 4, 0);
    *out++ = 0x71000421u;                                  /* subs w1,w1,#1 */
    uint32_t *finished = out++;
    aj_counted_poll(&out, start);
    aj_counted_patch(finished, out, 0x54000000u);            /* b.eq */
    *out++ = 0x35000064u;                                  /* cbnz w4, store_s */
    *out++ = 0xfd000061u;                                  /* str d1,[x3] */
    *out++ = 0x14000003u;                                  /* b publish */
    *out++ = 0x1e624025u;                                  /* fcvt s5,d1 */
    *out++ = 0xbd000065u;                                  /* str s5,[x3] */
    aj_counted_slot(&out, counter, 0, 1);
    if (load != updated) aj_counted_slot(&out, load, 2, 1);
    aj_counted_slot(&out, updated, 1, 1);
    *out++ = 0x2a0103e0u;                                  /* mov w0,w1 */
    *out++ = 0xd65f03c0u;                                  /* ret */
    return (int)(out - code);
}

static int aj_vector_update_f32_exact(const void *cell) {
    /* Only signed zero or integers with |x| <= 2^23. Each of up to 128
     * additions of [-128,127] leaves |x| < 2^24, hence both VM conversions
     * are exact at every step, including cancellation and signed zero. */
    uint32_t bits;
    memcpy(&bits, cell, sizeof bits);
    bits &= UINT32_C(0x7fffffff);
    if (!bits) return 1;
    if (bits < UINT32_C(0x3f800000) || bits > UINT32_C(0x4b000000)) return 0;
    unsigned shift = 150u - (bits >> 23);
    return !(bits & ((1u << shift) - 1u));
}

static unsigned aj_vector_update_trips(const AJCountedPlan *p, const Bender *frame,
                                      void **data, unsigned *f32) {
    int lo = aj_fill_index(frame[p->counter]), hi = aj_fill_index(frame[p->bound]);
    if (lo < 0 || hi <= lo || !aj_fp_default()) return 0;
    void *cell = bender_auto_jit_vector_update_cell(frame[p->receiver], p->index, f32);
    if (!cell) return 0;
    if (*f32) {
        if (!aj_vector_update_f32_exact(cell)) return 0;
    } else {
        /* ARM64 NaN-boxed finite doubles use exactly their IEEE bits.
         * The generous 2^64 cap plus 128 signed-byte additions cannot
         * produce overflow, even with rounding at each addition. */
        uint64_t bits;
        memcpy(&bits, cell, sizeof bits);
        if ((bits & UINT64_C(0x7fffffffffffffff)) > UINT64_C(0x43f0000000000000)) return 0;
    }
    /* PUT_INDEX may collect even on an overwrite. This chunk does not
     * allocate, grow, store references or change any of the gate inputs. */
    if (bender_native_gc_due()) return 0;
    *data = cell;
    unsigned trips = 1 + (unsigned)(hi - lo - 1) / p->stride;
    return trips < AJ_COUNTED_BATCH ? trips : AJ_COUNTED_BATCH;
}
#endif

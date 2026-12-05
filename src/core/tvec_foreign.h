/* AI-authored foreign-NaN tracking for f64/f32 typed vectors.
 * BenderTVec.foreign_nan is set when an element may hold bits that no Bender
 * number can carry: an f64 NaN with any of bits 47..50 set (the NaN-box tag
 * space; loads canonicalize it) or an f32 NaN with any of bits 18..21 set or
 * the quiet bit clear (loads quiet and canonicalize it). Stores of Bender
 * numbers never create such bits, so only raw byte paths (from-buffer,
 * unmarshal) scan, and raw copies inherit the source flag. The flag is never
 * cleared. Native typed-array kernels skip load canonicalization only when
 * every receiver is clean; the VM always canonicalizes. */
static int tv_foreign_scan(const BenderTVec *v) {
    if (v->kind == TV_F64) {
        const uint64_t *p = v->data;
        uint64_t any = 0;
        for (int64_t i = 0; i < v->length; i++)
            any |= (uint64_t)((p[i] & UINT64_C(0x7FF7800000000000)) > UINT64_C(0x7FF0000000000000));
        return any != 0;
    }
    if (v->kind == TV_F32) {
        const uint32_t *p = v->data;
        uint32_t any = 0;
        for (int64_t i = 0; i < v->length; i++) {
            uint32_t u = p[i];
            any |= (uint32_t)((u & 0x7FFFFFFFu) > 0x7F800000u &&
                              ((u & 0x003C0000u) || !(u & 0x00400000u)));
        }
        return any != 0;
    }
    return 0;
}
static void tv_foreign_note(BenderTVec *v) {
    if (!v->foreign_nan) v->foreign_nan = (uint8_t)tv_foreign_scan(v);
}
static void tv_foreign_inherit(BenderTVec *dst, const BenderTVec *src) {
    if (dst->kind == src->kind) dst->foreign_nan |= src->foreign_nan;
}

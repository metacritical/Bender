/* AI-authored copy serialization. Version 0: kind byte, marshal int64
 * element count, then exact little-endian element bits. No numeric conversion. */
static void tv_bytes_copy(void *dst, const void *src, size_t n, size_t z);
static void tv_marshal(void *p, BenderMarshalContext *ctx) {
    BenderTVec *v = p;
    size_t z = tv_sizes[v->kind];
    if ((uint64_t)v->length > INT32_MAX / z)
        bender_panic("tvec: marshal payload exceeds buffer limit");
    bender_marshal_abstract(ctx, p);
    bender_marshal_byte(ctx, 0);
    bender_marshal_byte(ctx, v->kind);
    bender_marshal_int64(ctx, v->length);
    const uint16_t one = 1;
    if (*(const uint8_t *)&one) {
        bender_marshal_bytes(ctx, v->data, (size_t)v->length * z);
    } else {
        uint8_t raw[8];
        for (int64_t i = 0; i < v->length; i++) {
            tv_bytes_copy(raw, (const uint8_t *)v->data + (size_t)i * z, 1, z);
            bender_marshal_bytes(ctx, raw, z);
        }
    }
}
static void *tv_unmarshal(BenderMarshalContext *ctx) {
    if (bender_unmarshal_byte(ctx) != 0) bender_panic("tvec: unknown wire version");
    uint8_t kind = bender_unmarshal_byte(ctx);
    if (kind >= sizeof(tv_sizes)) bender_panic("tvec: unknown wire kind");
    int64_t length = bender_unmarshal_int64(ctx);
    size_t z = tv_sizes[kind];
    /* The marshal buffer's existing signed 32-bit limit also bounds allocation.
     * Validate bytes before allocating, so a short malicious input is cheap. */
    if (length < 0 || (uint64_t)length > INT32_MAX / z ||
            (uint64_t)length > (SIZE_MAX - 64) / z)
        bender_panic("tvec: invalid wire length");
    size_t bytes = (size_t)length * z;
    if (bytes) bender_unmarshal_ensure(ctx, bytes - 1);
    BenderTVec *v = tv_new(kind, length);
    bender_unmarshal_abstract_reuse(ctx, v);
    if (bytes) {
        tv_bytes_copy(v->data, ctx->data, (size_t)length, z);
        ctx->data += bytes;
        tv_foreign_note(v);
    }
    return v;
}

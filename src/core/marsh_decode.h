/* AI-authored defensive decode helpers. Encoded counts require wire bytes;
 * function slot metadata instead uses the VM's semantic slot ceiling.
 * Internal only; shared by normal and amalgamated builds. */
#ifndef BENDER_MARSH_DECODE_H
#define BENDER_MARSH_DECODE_H

static void marsh_require_bytes(const uint8_t *data, const uint8_t *end, size_t n) {
    if (data > end || n > (size_t) (end - data))
        bender_panic("unexpected end of source");
}

static void marsh_require_items(const uint8_t *data, const uint8_t *end,
                                int32_t count, size_t wire_min, size_t item_size) {
    if (count < 0 || (size_t) count > SIZE_MAX / item_size)
        bender_panic("unmarshal allocation overflow");
    /* Division avoids overflowing either wire or allocation arithmetic. */
    if (data > end || (size_t) count > (size_t) (end - data) / wire_min)
        bender_panic("unexpected end of source");
}

static void marsh_require_slots(int32_t count) {
    /* Same semantic ceiling as bender_verify, NOT a remaining-byte bound:
     * legitimate sparse function metadata need not encode each unused slot. */
    if (count < 0 || count > (1 << 24))
        bender_panic("unmarshal slot count out of range");
}

static void marsh_require_stack(int32_t stackstart, int32_t capacity,
                                const uint8_t *data, const uint8_t *end) {
    if ((size_t) capacity > SIZE_MAX / sizeof(Bender))
        bender_panic("unmarshal allocation overflow");
    /* Each 4-cell frame header encodes at least flags/prev/pc/function (4
     * bytes); every other cell below stackstart-4 encodes at least one byte.
     * Pending arguments above stackstart are NOT encoded by marshal_one_fiber;
     * those nil-restored metadata slots need a separate resource policy. */
    marsh_require_bytes(data, end, (size_t) stackstart - BENDER_FRAME_SIZE);
}

static void marsh_validate_frame_envs(BenderFiber *fiber, int cleanup) {
    for (int32_t i = fiber->frame; i > 0;) {
        BenderStackFrame *frame = bender_stack_frame(fiber->data + i);
        BenderFuncEnv *env = frame->env;
        /* An unresolved cleanup REF has no authoritative layout. It is
         * decoded only to release channel claims, never resumed or executed. */
        int placeholder = cleanup && !frame->func->def->bytecode;
        if (env && !placeholder) {
            int64_t offset = env->offset;
            if (offset < 0) offset = -offset;
            if (env->length != frame->func->def->slotcount ||
                    (offset && (offset != i || env->as.fiber != fiber)))
                bender_panic("fiber stackframe has inconsistent environment");
        }
        i = frame->prevframe;
    }
}

#endif

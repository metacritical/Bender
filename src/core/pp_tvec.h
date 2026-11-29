/* AI-authored pp integration: use the same depth, line wrapping and limits as arrays. */
static void pretty_tvec(struct pretty *S, Bender x) {
    int32_t before = S->buffer->count;
    bender_tvec_start(S->buffer, x);
    S->align += S->buffer->count - before;
    const int align = S->leaf_align = S->align;
    int64_t n = bender_tvec_length(x);
    S->depth--;
    if (!S->depth) {
        bender_buffer_push_cstring(S->buffer, "...");
        S->align += 3;
    } else {
        for (int64_t i = 0; i < n; i++) {
            if (i) print_newline(S, align);
            if (i == 3 && n > BENDER_PRETTY_ARRAY_LIMIT && !(S->flags & BENDER_PRETTY_NOTRUNC)) {
                bender_buffer_push_cstring(S->buffer, "...");
                S->align += 3;
                i = n - 3;
                print_newline(S, align);
            }
            before = S->buffer->count;
            bender_tvec_element(S->buffer, x, i);
            S->align += S->buffer->count - before;
        }
    }
    S->depth++;
    bender_buffer_push_cstring(S->buffer, "]>");
    S->align += 2;
}

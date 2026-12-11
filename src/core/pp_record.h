/* AI-authored pp/%m printing of GC records (docs/internals/records-design.md
 * section 8): struct-like, `<Name :field value ...>`, with :value fields
 * printed through bender_pretty_one so the pp depth limit, line wrapping
 * and cycle detection apply (a depth-21 tree prints `...` past the limit).
 * Included by pp.c next to pp_tvec.h. */
static void bender_pretty_one(struct pretty *S, Bender x);
static void pretty_record(struct pretty *S, Bender x) {
    void *p = bender_unwrap_abstract(x);
    const BenderRecordType *d = bender_record_desc(p);
    int32_t before = S->buffer->count;
    bender_buffer_push_u8(S->buffer, '<');
    bender_buffer_push_cstring(S->buffer, d->name);
    S->align += S->buffer->count - before;
    const int align = S->leaf_align = S->align + 1;
    S->depth--;
    if (!S->depth) {
        bender_buffer_push_cstring(S->buffer, " ...");
        S->align += 4;
    } else {
        for (int32_t i = 0; i < d->nfields; i++) {
            if (i) {
                print_newline(S, align);
            } else {
                bender_buffer_push_u8(S->buffer, ' ');
                S->align++;
            }
            before = S->buffer->count;
            bender_buffer_push_u8(S->buffer, ':');
            bender_buffer_push_bytes(S->buffer, (const uint8_t *) d->field_names[i],
                                     (int32_t) d->field_lens[i]);
            bender_buffer_push_u8(S->buffer, ' ');
            if (d->kinds[i] != BENDER_RECORD_KIND_VALUE) {
                bender_record_describe_numeric(S->buffer, d, p, i);
                S->align += S->buffer->count - before;
            } else {
                S->align += S->buffer->count - before;
                Bender v;
                memcpy(&v, (const char *) p + d->offsets[i], sizeof(Bender));
                bender_pretty_one(S, v);
            }
        }
    }
    S->depth++;
    bender_buffer_push_u8(S->buffer, '>');
    S->align++;
}

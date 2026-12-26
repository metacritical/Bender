/* AI-authored dispatch forms for the shared Bender reader. */

static int conditional_start(BenderParser *p, BenderParseState *state, uint8_t c) {
    (void) p;
    if (c == '@' && !(state->flags & PFLAG_CONDITIONAL_SPLICE)) {
        state->flags |= PFLAG_CONDITIONAL_SPLICE;
        return 1;
    }
    state->consumer = root;
    return 0;
}

static int hash_dispatch(BenderParser *p, BenderParseState *state, uint8_t c) {
    (void) p;
    switch (c) {
        case '@':
            state->flags = PFLAG_READERMAC | ';';
            state->consumer = root;
            return 1;
        case '_':
            state->flags = PFLAG_DISCARD;
            state->consumer = root;
            return 1;
        case '?':
            state->flags = PFLAG_CONDITIONAL;
            state->consumer = conditional_start;
            return 1;
        default:
            state->flags = PFLAG_COMMENT;
            state->consumer = comment;
            return 0;
    }
}

/* Returns 1 if the value was consumed, or 0 to deliver the selected form. */
static int select_reader_branch(BenderParser *p, BenderParseState frame, Bender *value) {
    BenderParseState *parent = p->states + p->statecount - 2;
    if ((frame.flags & PFLAG_CONDITIONAL_SPLICE) &&
            (p->statecount == 2 || !(parent->flags & PFLAG_CONTAINER))) {
        p->error = "splicing reader conditional must be inside a collection";
        return 1;
    }
    if (!bender_checktype(*value, BENDER_TUPLE) ||
            (bender_tuple_flag(bender_unwrap_tuple(*value)) & BENDER_TUPLE_FLAG_BRACKETCTOR)) {
        p->error = "reader conditional expects a list";
        return 1;
    }
    const Bender *branches = bender_unwrap_tuple(*value);
    int32_t count = bender_tuple_length(branches);
    if (count & 1) {
        p->error = "reader conditional expects feature/form pairs";
        return 1;
    }
    int32_t selected = -1;
    Bender host_feature = bender_ckeywordv("bender");
    Bender fallback = bender_ckeywordv("default");
    for (int32_t i = 0; i < count; i += 2) {
        if (!bender_checktype(branches[i], BENDER_KEYWORD)) {
            p->error = "reader conditional expects a keyword feature";
            return 1;
        }
        if (selected < 0 &&
                (bender_equals(branches[i], host_feature) || bender_equals(branches[i], fallback)))
            selected = i + 1;
    }
    if (selected < 0) return 1;
    *value = branches[selected];
    if (!(frame.flags & PFLAG_CONDITIONAL_SPLICE)) return 0;

    if (!bender_checktype(*value, BENDER_TUPLE)) {
        p->error = "splicing reader conditional expects a list or vector branch";
        return 1;
    }
    const Bender *forms = bender_unwrap_tuple(*value);
    int32_t length = bender_tuple_length(forms);
    for (int32_t i = 0; i < length; ++i) push_arg(p, forms[i]);
    parent->argn += length;
    return 1;
}

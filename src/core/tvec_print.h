/* AI-authored element descriptions; no numeric boxing or lossy wide loads. */
/* The amalgamation includes this before pp.c. */
void bender_number_to_string_b(BenderBuffer *buffer, double x);
int bender_tvec_check(Bender x) { return bender_checkabstract(x, &tv_type) != NULL; }
int64_t bender_tvec_length(Bender x) { return ((BenderTVec *)bender_unwrap_abstract(x))->length; }
void bender_tvec_start(BenderBuffer *b, Bender x) {
    BenderTVec *v = bender_unwrap_abstract(x);
    bender_buffer_push_cstring(b, "<core/tvec :");
    bender_buffer_push_cstring(b, tv_names[v->kind]);
    bender_buffer_push_cstring(b, " [");
}
void bender_tvec_element(BenderBuffer *b, Bender x, int64_t i) {
    BenderTVec *v = bender_unwrap_abstract(x);
    char s[96];
    switch (v->kind) {
#define TV_PRINT(K,T,F,C) case K: snprintf(s, sizeof s, F, (C)((T *)v->data)[i]); break;
        TV_PRINT(TV_U8,uint8_t,"%llu",unsigned long long)
        TV_PRINT(TV_U16,uint16_t,"%llu",unsigned long long)
        TV_PRINT(TV_U32,uint32_t,"%llu",unsigned long long)
        TV_PRINT(TV_U64,uint64_t,"%llu",unsigned long long)
        TV_PRINT(TV_S8,int8_t,"%lld",long long)
        TV_PRINT(TV_S16,int16_t,"%lld",long long)
        TV_PRINT(TV_S32,int32_t,"%lld",long long)
        TV_PRINT(TV_S64,int64_t,"%lld",long long)
#undef TV_PRINT
        case TV_F32: {
            float f = ((float *)v->data)[i];
            /* First significant-digit precision that round-trips to binary32. */
            if (f == 0) { bender_buffer_push_u8(b, '0'); return; }
            for (int precision = 1; precision <= 9; precision++) {
                char fmt[] = "%.1g";
                double parsed;
                fmt[2] = (char)('0' + precision);
                bender_number_snprintf(s, sizeof s, fmt, (double)f);
                if (isnan(f) || (!bender_scan_number((const uint8_t *)s, (int32_t)strlen(s), &parsed) && (float)parsed == f)) break;
            }
            break;
        }
        default:
            bender_number_to_string_b(b, ((double *)v->data)[i]);
            return;
    }
    bender_buffer_push_cstring(b, s);
}
static void tv_print(void *p, BenderBuffer *buf) {
    Bender x = bender_wrap_abstract(p);
    BenderTVec *v = p;
    bender_tvec_start(buf, x);
    for (int64_t i = 0; i < v->length; i++) {
        if (i) bender_buffer_push_u8(buf, ' ');
        bender_tvec_element(buf, x, i);
    }
    bender_buffer_push_cstring(buf, "]>");
}
BENDER_CORE_FN(tv_cequal,"(tvec/equal? x y)","Compare typed vectors by kind, length and numeric elements; NaNs compare unequal, signed zeros compare equal. Non-vectors return false.") {
    bender_fixarity(argc, 2);
    if (!bender_tvec_check(argv[0]) || !bender_tvec_check(argv[1])) return bender_wrap_false();
    BenderTVec *a = bender_unwrap_abstract(argv[0]), *b = bender_unwrap_abstract(argv[1]);
    if (a->kind != b->kind || a->length != b->length) return bender_wrap_false();
    if (a->kind < TV_F32) return bender_wrap_boolean(!memcmp(a->data, b->data, (size_t)a->length * tv_sizes[a->kind]));
    for (int64_t i = 0; i < a->length; i++) {
        double x = a->kind == TV_F32 ? ((float *)a->data)[i] : ((double *)a->data)[i];
        double y = b->kind == TV_F32 ? ((float *)b->data)[i] : ((double *)b->data)[i];
        if (x != y) return bender_wrap_false();
    }
    return bender_wrap_true();
}

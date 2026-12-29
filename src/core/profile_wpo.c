/* AI-authored Stage 1 training. Keep a value snapshot with each observation:
 * weak FuncDefs can be gone or their addresses reused by dump time. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "gc.h"
#include "util.h"
#endif
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

void bender_profile_wpo_start(void) {
    bender_profile_start();
    const char *mode = getenv("BENDER_WPO_TRAIN_VM");
    bender_vm.profile_wpo = mode && !strcmp(mode, "1") ? 2 : 1;
#ifdef BENDER_NATIVE_EXECUTORS
    bender_native_gate_refresh();
#endif
}

void bender_profile_wpo_snapshot(BenderTable *entry, const BenderFuncDef *def) {
    BenderArray *words = bender_array(def->bytecode_length);
    bender_gcroot(bender_wrap_array(words));
    for (int32_t pc = 0; pc < def->bytecode_length; ++pc)
        bender_array_push(words, bender_wrap_number(def->bytecode[pc]));
    bender_table_put_raw(entry, bender_ckeywordv("wpo-words"), bender_wrap_array(words));
    bender_gcunroot(bender_wrap_array(words));
    /* Preallocate only for definitions that have indexed read sites. */
    for (int32_t pc = 0; pc < def->bytecode_length; ++pc) {
        uint32_t op = def->bytecode[pc] & 0xff;
        if (op != JOP_GET && op != JOP_GET_INDEX && op != JOP_IN && op != JOP_IN_IMMEDIATE) continue;
        BenderArray *sizes = bender_array(3 * def->bytecode_length);
        bender_gcroot(bender_wrap_array(sizes));
        for (int32_t i = 0; i < 3 * def->bytecode_length; ++i)
            bender_array_push(sizes, bender_wrap_integer(0));
        bender_table_put_raw(entry, bender_ckeywordv("wpo-lengths"), bender_wrap_array(sizes));
        bender_gcunroot(bender_wrap_array(sizes));
        break;
    }
}

/* No getter, callback, allocation, payload pointer or borrowed reference.
 * Count attempts before the access, including invalid indices. */
void bender_profile_wpo_read(BenderArray *sizes, int32_t pc, uint32_t word, Bender receiver) {
    uint32_t op = word & 0xff;
    if (op != JOP_GET && op != JOP_GET_INDEX && op != JOP_IN && op != JOP_IN_IMMEDIATE) return;
    int32_t length;
    switch (bender_type(receiver)) {
        case BENDER_ARRAY: length = bender_unwrap_array(receiver)->count; break;
        case BENDER_TUPLE: length = bender_tuple_length(bender_unwrap_tuple(receiver)); break;
        case BENDER_BUFFER: length = bender_unwrap_buffer(receiver)->count; break;
        case BENDER_STRING:
        case BENDER_KEYWORD:
        case BENDER_SYMBOL: length = bender_string_length(bender_unwrap_string(receiver)); break;
        default: return;
    }
    Bender *row = sizes->data + 3 * pc;
    int32_t count = bender_unwrap_integer(row[0]);
    if (count < INT32_MAX) row[0] = bender_wrap_integer(count + 1);
    if (!count || length < bender_unwrap_integer(row[1])) row[1] = bender_wrap_integer(length);
    if (!count || length > bender_unwrap_integer(row[2])) row[2] = bender_wrap_integer(length);
}

void bender_profile_wpo_export(BenderTable *info, BenderTable *entry) {
    Bender words = bender_table_get(entry, bender_ckeywordv("wpo-words"));
    if (bender_checktype(words, BENDER_ARRAY)) {
        bender_table_put(info, bender_ckeywordv("wpo-words"), words);
        bender_table_put(info, bender_ckeywordv("wpo-training"),
                         bender_ckeywordv(bender_vm.profile_wpo == 2 ? "vm" : "mixed"));
        Bender raw = bender_table_get(entry, bender_ckeywordv("wpo-lengths"));
        if (!bender_checktype(raw, BENDER_ARRAY)) return;
        BenderArray *sizes = bender_unwrap_array(raw);
        BenderArray *rows = bender_array(0);
        bender_gcroot(bender_wrap_array(rows));
        for (int32_t i = 0; i < sizes->count; i += 3) {
            if (!bender_unwrap_integer(sizes->data[i])) continue;
            BenderArray *row = bender_array(4);
            bender_gcroot(bender_wrap_array(row));
            bender_array_push(row, bender_wrap_integer(i / 3));
            for (int j = 0; j < 3; ++j) bender_array_push(row, sizes->data[i + j]);
            bender_array_push(rows, bender_wrap_array(row));
            bender_gcunroot(bender_wrap_array(row));
        }
        bender_table_put(info, bender_ckeywordv("wpo-lengths"), bender_wrap_array(rows));
        bender_gcunroot(bender_wrap_array(rows));
    }
}

/* Bind the companion workload to the actual dump, including its final LF.
 * Same non-security content check as boot's aot-fnv64. */
uint64_t bender_profile_wpo_checksum(const BenderBuffer *buf) {
    uint64_t h = UINT64_C(14695981039346656037);
    for (int32_t i = 0; i < buf->count; ++i)
        h = (h ^ buf->data[i]) * UINT64_C(1099511628211);
    return (h ^ 10u) * UINT64_C(1099511628211);
}

void bender_profile_wpo_record(BenderTable *rec) {
    char text[32];
    snprintf(text, sizeof(text), "%llu", (unsigned long long)bender_vm.profile_wpo_checksum);
    bender_table_put(rec, bender_ckeywordv("wpo-checksum"), bender_cstringv(text));
}

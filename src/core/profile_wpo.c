/* AI-authored Stage 1 training. Keep a value snapshot with each observation:
 * weak FuncDefs can be gone or their addresses reused by dump time. */
#ifndef BENDER_AMALG
#include "features.h"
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
}

void bender_profile_wpo_export(BenderTable *info, BenderTable *entry) {
    Bender words = bender_table_get(entry, bender_ckeywordv("wpo-words"));
    if (bender_checktype(words, BENDER_ARRAY)) {
        bender_table_put(info, bender_ckeywordv("wpo-words"), words);
        bender_table_put(info, bender_ckeywordv("wpo-training"),
                         bender_ckeywordv(bender_vm.profile_wpo == 2 ? "vm" : "mixed"));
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

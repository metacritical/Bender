/* AI-authored adversarial semantic checks for the VM-owned self-load.
 * Work only on copies; submit matching words on both sides so the test
 * genuinely reaches the structural verifier, not the memcmp rejection. */
#include <bender.h>
#include <assert.h>
#include <string.h>

void scan_partition_proof(BenderTable *env) {
    Bender value = bender_table_get(env, bender_ckeywordv("scan-sort"));
    assert(bender_checktype(value, BENDER_FUNCTION));
    BenderFuncDef *live = bender_unwrap_function(value)->def;
    assert(bender_native_try_attach(live) || live->native_code);
    assert(live->native_code && bender_native_matches(live, live->native_code));
    BenderNativeCode n = *live->native_code;
    BenderFuncDef d = *live;
    assert(d.bytecode_length == 39 && n.region_mask_words == 1);
    uint32_t w[39];
    memcpy(w, d.bytecode, sizeof w);
    d.bytecode = w;
    n.words = w;
    uint64_t mask = n.region_mask[0];
    n.region_mask = &mask;
    assert(!(mask & 1) && bender_native_matches(&d, &n));
    mask |= 1;
    assert(!bender_native_matches(&d, &n));
    mask &= ~UINT64_C(1);
    w[37] = JOP_JUMP | ((uint32_t)-37 << 8); /* reachable head from native */
    assert(!bender_native_matches(&d, &n));
    w[37] = live->bytecode[37];
    w[32] = JOP_JUMP_IF_NOT | (10u << 8) | ((uint32_t)-32 << 16);
    assert(!bender_native_matches(&d, &n));
    w[32] = live->bytecode[32];
    w[2] = w[0];
    assert(!bender_native_matches(&d, &n));
    w[2] = live->bytecode[2];
    /* Alias each comparison's RHS to its just-written element slot. */
    w[13] = (w[13] & 0xffffffu) | (11u << 24);
    w[18] = (w[18] & 0xffffffu) | (11u << 24);
    assert(!bender_native_matches(&d, &n));
}

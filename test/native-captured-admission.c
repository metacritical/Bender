/* AI-authored exact admission regression, no closure pointers in descriptors. */
#include <bender.h>
#include <assert.h>
#include <string.h>
static BenderNativeStep noop(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    (void)f; (void)d; (void)pc; return BENDER_NATIVE_VM;
}
int main(void) {
    uint32_t words[] = {67108909,33554733,16777738,50331949,16908294,16777517,16777743,67109423,65835,67109677,50397194,16778029,50331916,259};
    uint32_t descriptor_words[14]; memcpy(descriptor_words, words, sizeof words);
    int32_t env = -1; uint64_t mask = 1;
    BenderSourceMapping source[14] = {{0}};
    BenderFuncDef d; memset(&d, 0, sizeof d);
    BenderNativeCode n; memset(&n, 0, sizeof n);
    d.bytecode = words; d.bytecode_length = 14; d.slotcount = 4;
    d.flags = 0x60dc0000; d.environments_length = 1; d.environments = &env;
    d.sourcemap = source; d.source = (const uint8_t *)"fixture";
    d.name = (const uint8_t *)"leaf";
    n.execute = noop; n.words = descriptor_words; n.region_mask = &mask;
    n.length = 14; n.slotcount = 4; n.flags = d.flags; n.region_mask_words = 1;
    assert(bender_native_matches(&d, &n));
    mask = 3; assert(!bender_native_matches(&d, &n)); mask = 1;
    env = 0; assert(!bender_native_matches(&d, &n)); env = -1;
    n.shift_boundary_contract = 1; assert(!bender_native_matches(&d, &n)); n.shift_boundary_contract = 0;
    mask = UINT64_C(1) << 63; assert(!bender_native_matches(&d, &n)); mask = 1;
    n.known_capture_mask = &mask; assert(!bender_native_matches(&d, &n)); n.known_capture_mask = NULL;
    n.constants_length = 1; assert(!bender_native_matches(&d, &n)); n.constants_length = 0;
    d.source = NULL; assert(!bender_native_matches(&d, &n)); d.source = (const uint8_t *)"fixture";
    for (int i = 0; i < 14; i++) {
        words[i] ^= 256; assert(!bender_native_matches(&d, &n)); words[i] ^= 256;
        descriptor_words[i] ^= 256; assert(!bender_native_matches(&d, &n)); descriptor_words[i] ^= 256;
        words[i] ^= 256; descriptor_words[i] ^= 256;
        assert(!bender_native_matches(&d, &n));
        words[i] ^= 256; descriptor_words[i] ^= 256;
    }
    return 0;
}

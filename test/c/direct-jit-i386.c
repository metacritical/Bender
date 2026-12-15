/* AI-authored cross-encoder driver; no target process or host JIT required.
 * Only request the i386 encoder. The validator is covered by native tests. */
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#define BENDER_DIRECT_X86 1
#define BENDER_DOUBLE_OFFSET 0xffff
enum { AJ_OPS = 32 };
#include <bender-jit-direct.h>
int main(void) {
    assert(aj_x87_default(0x037f));
    for (unsigned bit = 0; bit < 13; ++bit) {
        if (bit != 6 && bit != 7) assert(!aj_x87_default(0x037f ^ (1u << bit)));
    }
    /* Literal NANBOX_32 words, including a tag payload that would look
     * like a subnormal if it were reinterpreted as a double. */
    uint64_t bound = UINT64_C(0x4070000000000000);
    assert(!aj_x86_input_ok(0, bound));
    assert(!aj_x86_input_ok(UINT64_C(0x0000fffeffffffff), bound));
    assert(aj_x86_input_ok(UINT64_C(0x0000ffff00000000), bound));
    assert(aj_x86_input_ok(UINT64_C(0x8000ffff00000000), bound));
    assert(!aj_x86_input_ok(UINT64_C(0x0000ffff00000001), bound));
    assert(!aj_x86_input_ok(UINT64_C(0x8000ffffffffffff), bound));
    assert(!aj_x86_input_ok(UINT64_C(0x0010ffff00000000), bound));
    assert(!aj_x86_input_ok(UINT64_C(0x3f70fffeffffffff), bound));
    assert(aj_x86_input_ok(UINT64_C(0x3f70ffff00000000), bound));
    assert(aj_x86_input_ok(UINT64_C(0xbf70ffff00000000), bound));
    assert(!aj_x86_input_ok(UINT64_C(0x3f70ffff00000001), bound));
    assert(aj_x86_input_ok(UINT64_C(0xc070ffff00000000), bound));
    assert(!aj_x86_input_ok(UINT64_C(0xc070ffff00000001), bound));
    assert(!aj_x86_input_ok(UINT64_C(0x7ff0ffff00000000), bound));
    assert(!aj_x86_input_ok(UINT64_C(0x7ff8ffff00000000), bound));
    unsigned n;
    while (scanf("%u", &n) == 1) {
        if (!n || n > AJ_OPS) return 1;
        uint32_t out[AJ_CODE_WORDS];
        AJEmitter e = aj_begin(out);
        for (unsigned i = 0; i < n; ++i) {
            unsigned op, a, b, c, imm;
            if (scanf("%u%u%u%u%u", &op, &a, &b, &c, &imm) != 5 ||
                op > AJ_MUL || a > 7 || b > 7 || imm > 1 || c > (imm ? 255u : 7u))
                return 2;
            aj_math(&e, op, a, b, c, imm);
        }
        int words = aj_finish(&e, out);
        if (words < 1 || words > AJ_CODE_WORDS) return 3;
        for (int i = 0; i < 4 * words; ++i) printf("%02x", ((unsigned char *)out)[i]);
        puts("");
    }
    return ferror(stdin) || ferror(stdout);
}

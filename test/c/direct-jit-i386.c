/* AI-authored cross-encoder driver; no target process or host JIT required.
 * Only request the i386 encoder. The validator is covered by native tests. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#define BENDER_DIRECT_X86 1
enum { AJ_OPS = 32 };
#include <bender-jit-direct.h>
int main(void) {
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

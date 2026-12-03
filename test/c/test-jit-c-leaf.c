/* AI-authored numeric frame oracle for the freestanding C backends. */
#include <bender-auto-jit.h>
#include <assert.h>
#include <float.h>
#include <math.h>
#ifdef AJ_USE_C
static void run_leaf(double s[8]) {
    s[4] = s[0] + s[1];
    s[5] = s[0] - s[1];
    s[6] = s[4] * s[5];
    s[7] = s[6] + s[2];
    s[5] = s[7] - s[3];
    s[4] = s[5] * s[1];
    s[2] = s[4] + s[6];
    s[7] = s[2] - s[7];
}

int main(void) {
    const uint32_t words[] = {
        JOP_ADD | (4 << 8) | (0 << 16) | (1 << 24),
        JOP_SUBTRACT | (5 << 8) | (0 << 16) | (1 << 24),
        JOP_MULTIPLY | (6 << 8) | (4 << 16) | (5 << 24),
        JOP_ADD | (7 << 8) | (6 << 16) | (2 << 24),
        JOP_SUBTRACT | (5 << 8) | (7 << 16) | (3 << 24),
        JOP_MULTIPLY | (4 << 8) | (5 << 16) | (1 << 24),
        JOP_ADD | (2 << 8) | (4 << 16) | (6 << 24),
        JOP_SUBTRACT | (7 << 8) | (2 << 16) | (7 << 24),
        JOP_RETURN | (7 << 8)
    };
    const double values[] = {-256., -0.0, 0.0, 0x1p-1074, -DBL_MIN, 0.1, 256.};
    BenderFuncDef d = {0};
    uint32_t copy[9];
    memcpy(copy, words, sizeof words);
    d.bytecode = copy;
    d.bytecode_length = 9;
    d.slotcount = 8;
    d.arity = d.min_arity = d.max_arity = 4;
    unsigned hits = 0;
    for (unsigned i = 0; i < 2401; ++i) {
        unsigned x = i;
        Bender slots[8];
        double expect[8];
        for (int j = 0; j < 8; ++j) {
            expect[j] = j < 4 ? values[x % 7] : -42.0;
            slots[j].number = expect[j];
            x /= 7;
        }
        run_leaf(expect);
        if (!aj_enter(&d, slots)) {
            assert(i < AJ_HOT - 1);
            continue;
        }
        ++hits;
        for (int j = 0; j < 8; ++j) assert(!memcmp(&slots[j].number, expect + j, sizeof(double)));
    }
    assert(hits == 2401 - AJ_HOT + 1 && AJ_READ(aj_published) == 1);
    Bender slots[8];
    for (int j = 0; j < 8; ++j) slots[j].number = 1;
    slots[3].number = INFINITY;
    assert(!aj_enter(&d, slots) && slots[7].number == 1);
    copy[3] |= 128;
    slots[3].number = 1;
    assert(!aj_enter(&d, slots) && slots[7].number == 1);
    printf("%s: %u whole-frame comparisons\n", AJ_BACKEND, hits);
    return 0;
}
#else
int main(void) { return 77; }
#endif

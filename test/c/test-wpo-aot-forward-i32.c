/* The generated lexical child takes and returns raw signed values.
 * AI-authored by OpenAI GPT-6.2 Sol Fast. */
#include <assert.h>
#include "native.c"

int main(void) {
    int (*const child)(MachineRun *, unsigned, int32_t, int32_t, int32_t *) = TEST_I32_CHILD;
    MachineRun run = {0};
    int32_t result = 0;

    assert(child(&run, 1, 7, 24, &result) && result == -17);
    assert(child(&run, 1, INT32_MIN, 0, &result) && result == INT32_MIN);
    assert(!child(&run, 1, INT32_MAX, -1, &result) && result == INT32_MIN);
    assert(!child(&run, 1, INT32_MIN, 1, &result) && result == INT32_MIN);
    return 0;
}

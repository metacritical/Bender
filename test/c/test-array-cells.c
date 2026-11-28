/* AI-authored extension contract: only public array APIs own storage. */
#include <assert.h>
#include <bender.h>
int main(void) {
    assert(!bender_init());
    BenderArray *a = bender_array(1);
    bender_gcroot(bender_wrap_array(a));
    for (int round = 0; round < 50; round++) {
        bender_array_setcount(a, 0);
        for (int i = 0; i < 100; i++) bender_array_push(a, bender_wrap_integer(i));
        for (int i = 0; i < 100; i++) assert(bender_unwrap_integer(a->data[i]) == i);
        bender_array_setcount(a, 1);
        a->data[0] = bender_wrap_integer(42); /* supported element mutation */
        bender_collect();
        assert(bender_unwrap_integer(a->data[0]) == 42);
    }
    bender_gcunroot(bender_wrap_array(a));
    bender_deinit();
    return 0;
}

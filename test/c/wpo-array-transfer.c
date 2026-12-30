/* AI-authored linked array-transfer differential for states unavailable in Bender. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "native.c"
#include <bender-native-poll.h>

static BenderFiber *make_fiber(BenderFunction *fn, BenderArray *dst, BenderArray *src) {
    Bender args[] = {bender_wrap_array(dst), bender_wrap_array(src),
                     bender_wrap_integer(0), bender_wrap_integer(3)};
    BenderFiber *fiber = bender_fiber(fn, 64, 4, args);
    assert(fiber);
    return fiber;
}

static BenderArray *numbers(int count, int first, int step) {
    BenderArray *array = bender_array(count);
    for (int i = 0; i < count; i++)
        bender_array_push(array, bender_wrap_integer(first + i * step));
    return array;
}

static void overlap(BenderFunction *fn, int native) {
    BenderArray *src = numbers(4, 7, 1);
    BenderArray *dst = numbers(3, -1, 0);
    BenderFiber *fiber = make_fiber(fn, dst, src);
    if (native) assert(bender_native_register(fn, &ARRAY_TRANSFER_CODE));
    else assert(!fn->def->native_code);

    /* Copying forward into src + 1 propagates src[0] into every element.
     * A bulk memcpy/memmove would produce different values. Keep the
     * borrowed backing in bounds and restore ownership before collection. */
    int lock = bender_gclock();
    Bender *owned = dst->data;
    int32_t capacity = dst->capacity;
    dst->data = src->data + 1;
    dst->capacity = 3;
    Bender result;
    BenderSignal signal = bender_continue(fiber, bender_wrap_nil(), &result);
    dst->data = owned;
    dst->capacity = capacity;
    assert(signal == BENDER_SIGNAL_OK && bender_unwrap_integer(result) == 3);
    for (int i = 0; i < 4; i++) assert(bender_unwrap_integer(src->data[i]) == 7);
    bender_gcunlock(lock);
}

static void insufficient_room(BenderFunction *fn, int budget) {
    BenderArray *src = numbers(3, 7, 1);
    BenderArray *dst = numbers(3, -1, 0);
    BenderFiber *fiber = make_fiber(fn, dst, src);
    assert(bender_native_register(fn, &ARRAY_TRANSFER_CODE));
    BenderNativePollView view = {0};
    assert(bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION, sizeof(view), &view));
    *view.quantum = 1;
    *view.remaining = budget;
    uint32_t *pc = fn->def->bytecode;
    BenderNativeStep step = ARRAY_TRANSFER_CODE.execute(fiber, fn->def, &pc);
    *view.quantum = 0;
    assert(step == BENDER_NATIVE_INTERRUPT && *view.remaining == 0);
    /* IN doesn't poll: the store at the expiry latch has already committed. */
    assert(pc == fn->def->bytecode + 6);
    for (int i = 0; i < 3; i++)
        assert(bender_unwrap_integer(dst->data[i]) == (i < budget ? 7 + i : -1));
}

/* The fused container read does not push. An active frame may end exactly
 * at capacity, even though an ordinary push would need to grow the stack. */
static void full_frame(BenderFunction *fn) {
    BenderArray *src = numbers(3, 7, 1);
    BenderArray *dst = numbers(3, -1, 0);
    BenderFiber *fiber = make_fiber(fn, dst, src);
    assert(bender_native_register(fn, &ARRAY_CALL_CODE));
    int32_t capacity = fiber->capacity;
    fiber->capacity = fiber->stacktop;
    BenderNativePollView view = {0};
    assert(bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION, sizeof(view), &view));
    *view.quantum = 1;
    *view.remaining = 7;
    uint32_t *pc = fn->def->bytecode;
    BenderNativeStep result = ARRAY_CALL_CODE.execute(fiber, fn->def, &pc);
    fiber->capacity = capacity;
    *view.quantum = 0;
    assert(result == BENDER_NATIVE_VM && pc == fn->def->bytecode + 7);
    assert(*view.remaining == 1);
    for (int i = 0; i < 3; i++) assert(bender_unwrap_integer(dst->data[i]) == 7 + i);
    for (int k = 1; k <= 6; k++) assert(ARRAY_CALL_RETIRED[k] == (k <= 2 ? 4 : 3));
}

int main(int argc, char **argv) {
    assert(argc == 3 && !bender_init());
    FILE *source = fopen(argv[1], "rb");
    assert(source && !fseek(source, 0, SEEK_END));
    long size = ftell(source);
    assert(size > 0 && size <= INT32_MAX && !fseek(source, 0, SEEK_SET));
    char *bytes = malloc((size_t)size);
    assert(bytes && fread(bytes, 1, (size_t)size, source) == (size_t)size);
    assert(!fclose(source));
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    assert(!bender_dobytes(env, (const uint8_t *)bytes, (int32_t)size, argv[1], NULL));
    free(bytes);
    Bender binding;
    assert(bender_resolve(env, bender_csymbol("copy-in"), &binding));
    BenderFunction *fn = bender_unwrap_function(binding);

    if (!strcmp(argv[2], "full-frame")) {
        assert(bender_resolve(env, bender_csymbol("copy-call"), &binding));
        full_frame(bender_unwrap_function(binding));
    } else if (!strcmp(argv[2], "overlap")) {
        overlap(fn, 0);
        overlap(fn, 1);
    } else if (!strcmp(argv[2], "room")) {
        insufficient_room(fn, 1);
    } else {
        assert(!strcmp(argv[2], "room-exact"));
        insufficient_room(fn, 3);
    }
    bender_deinit();
    return 0;
}

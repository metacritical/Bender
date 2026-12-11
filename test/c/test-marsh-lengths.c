/* AI-authored bounded invalid-input and valid metadata compatibility tests.
 * No giant allocations, invalid function execution or crash/hang probes. */
#include MARSH_LENGTHS_AMALGAMATION
#include <assert.h>

static void rejected(const uint8_t *bytes, size_t len) {
    BenderTryState state;
    BenderSignal signal = bender_try(&state);
    if (!signal) (void) bender_unmarshal(bytes, len, 0, NULL, NULL);
    bender_restore(&state);
    assert(signal == BENDER_SIGNAL_ERROR);
    assert(bender_checktype(state.payload, BENDER_STRING));
    assert(strstr((const char *) bender_unwrap_string(state.payload), "unexpected end of source"));
    bender_collect();
}

static void helper_boundaries(void) {
    uint8_t data[8] = {0};
    marsh_require_bytes(data, data, 0);
    marsh_require_items(data, data + sizeof(data), 4, 2, sizeof(Bender));
    marsh_require_slots(4096); /* metadata does not need 4096 encoded bytes */
    marsh_require_stack(BENDER_FRAME_SIZE + 4, 32, data, data + sizeof(data));
    for (int which = 0; which < 3; which++) {
        BenderTryState state;
        BenderSignal signal = bender_try(&state);
        if (!signal) {
            if (which == 0) marsh_require_bytes(data, data + 3, 4);
            if (which == 1) marsh_require_items(data, data + 7, 4, 2, sizeof(Bender));
            if (which == 2) marsh_require_items(data, data + 8, 2, 1, SIZE_MAX);
        }
        bender_restore(&state);
        assert(signal == BENDER_SIGNAL_ERROR);
    }
}

int main(void) {
    assert(!bender_init());
    helper_boundaries();
    /* Counts stay tiny. There are fewer bytes than the stated values/pairs. */
    const uint8_t array[] = {LB_ARRAY, 4, 0};
    const uint8_t table[] = {LB_TABLE, 3, 0, 1, 2};
    const uint8_t tuple[] = {LB_TUPLE, 4, 0};
    const uint8_t string[] = {LB_STRING, 4, 'a'};
    rejected(array, sizeof(array));
    rejected(table, sizeof(table));
    rejected(tuple, sizeof(tuple));
    rejected(string, sizeof(string));

    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender fn;
    assert(!bender_dostring(env,
        "(asm '{:arity 0 :bytecode @[(ldn 4095) (retn)]})",
        "sparse-slot-metadata", &fn));
    bender_gcroot(fn);
    assert(bender_unwrap_function(fn)->def->slotcount == 4096);
    BenderBuffer *image = bender_buffer(0);
    bender_gcroot(bender_wrap_buffer(image));
    bender_marshal(image, fn, NULL, 0);
    assert(image->count < 4096);
    Bender copy = bender_unmarshal(image->data, (size_t) image->count, 0, NULL, NULL);
    bender_gcroot(copy);
    assert(bender_unwrap_function(copy)->def->slotcount == 4096);
    Bender out;
    assert(bender_pcall(bender_unwrap_function(copy), 0, NULL, &out, NULL) == BENDER_SIGNAL_OK);
    assert(bender_checktype(out, BENDER_NIL));
    bender_deinit();
    puts("AI-authored bounded marshal lengths and sparse slot metadata: passed");
    return 0;
}

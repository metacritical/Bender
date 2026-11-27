/* AI-authored standalone identity-cache tests. */
#include "callprof_ident.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    CallprofIdent c;
    int addresses[CALLPROF_IDENT_CAPACITY + 1];
    uint32_t words[] = {1,2,3,4,5,6,7,8,9};
    unsigned char name[] = {0xff, 0, 'n'}, source[] = {'s',0,'x'};
    CallprofIdentInput in = {&addresses[0], name, source, sizeof(name), sizeof(source), 42, words, 9};
    uint32_t original, id;
    unsigned i;
    callprof_ident_init(&c);
    original = callprof_ident_lookup(&c, &in);
    assert(original && callprof_ident_lookup(&c, &in) == original);
    in.address = &addresses[1]; assert(callprof_ident_lookup(&c, &in) == original);
    words[0]++; id = callprof_ident_lookup(&c, &in); assert(id && id != original); words[0]--;
    assert(callprof_ident_lookup(&c, &in) == original);
    name[0]--; assert(callprof_ident_lookup(&c, &in) != original); name[0]++;
    source[0]++; assert(callprof_ident_lookup(&c, &in) != original); source[0]--;
    in.line++; assert(callprof_ident_lookup(&c, &in) != original); in.line--;
    in.length--; assert(callprof_ident_lookup(&c, &in) != original); in.length++;
    assert(callprof_ident_lookup(&c, &in) == original);
    in.name = NULL; in.name_len = 0; id = callprof_ident_lookup(&c, &in); assert(id);
    in.name = name; assert(callprof_ident_lookup(&c, &in) != id);
    in.name_len = sizeof(name); in.source = NULL; in.source_len = 0;
    id = callprof_ident_lookup(&c, &in); in.source = source;
    assert(callprof_ident_lookup(&c, &in) != id);
    in.source_len = sizeof(source); assert(callprof_ident_lookup(&c, &in) == original);
    assert(callprof_ident_invalidate(&c) && c.epoch == 2);
    for (i = 0; i < CALLPROF_IDENT_CAPACITY; i++) assert(!c.slots[i].occupied);
    words[8]++; assert(callprof_ident_lookup(&c, &in) != original); words[8]--;
    assert(callprof_ident_lookup(&c, &in) == original);
    /* Unsampled middle words are intentionally not exact identity. */
    words[4]++; assert(callprof_ident_lookup(&c, &in) == original); words[4]--;
    /* Short first/last windows overlap; each sampled word affects the key. */
    in.length = 6;
    id = callprof_ident_lookup(&c, &in);
    for (i = 0; i < 6; i++) {
        words[i]++; assert(callprof_ident_lookup(&c, &in) != id); words[i]--;
        assert(callprof_ident_lookup(&c, &in) == id);
    }
    in.length = 9;
    callprof_ident_init(&c);
    for (i = 0; i < CALLPROF_IDENT_CAPACITY; i++) {
        in.address = &addresses[i]; assert(callprof_ident_lookup(&c, &in) == 1);
    }
    in.address = &addresses[i]; assert(!callprof_ident_lookup(&c, &in));
    assert(c.dropped == 1 && c.overflow == 1 && c.loss == CALLPROF_IDENT_LOSS_CAPACITY);
    c.dropped = UINT64_MAX - 1; assert(!callprof_ident_lookup(&c, &in));
    assert(c.dropped == UINT64_MAX);
    c.overflow = UINT64_MAX; assert(!callprof_ident_lookup(&c, &in));
    assert(c.dropped == UINT64_MAX && c.overflow == UINT64_MAX);
    callprof_ident_init(&c);
    in.address = &addresses[0];
    for (i = 0; i < CALLPROF_IDENT_CAPACITY; i++) {
        in.line = (int32_t)i;
        assert(callprof_ident_lookup(&c, &in) == i + 1);
    }
    in.line = CALLPROF_IDENT_CAPACITY;
    assert(!callprof_ident_lookup(&c, &in));
    assert(c.loss == CALLPROF_IDENT_LOSS_KEYS && c.dropped == 1 && c.overflow == 1);
    assert(!callprof_ident_lookup(&c, &in) && c.loss == CALLPROF_IDENT_LOSS_KEYS);
    /* Distinct addresses too, flushing pointer slots independently of keys. */
    callprof_ident_init(&c);
    for (i = 0; i < CALLPROF_IDENT_CAPACITY; i++) {
        in.address = &addresses[i]; in.line = (int32_t)i;
        assert(callprof_ident_lookup(&c, &in) == i + 1);
        assert(callprof_ident_invalidate(&c));
    }
    in.address = &addresses[i]; in.line = (int32_t)i;
    assert(!callprof_ident_lookup(&c, &in));
    assert(c.loss == CALLPROF_IDENT_LOSS_KEYS && c.dropped == 1 && c.overflow == 1);
    callprof_ident_init(&c); c.epoch = UINT64_MAX;
    assert(!callprof_ident_invalidate(&c) && c.loss == CALLPROF_IDENT_LOSS_EPOCH);
    callprof_ident_init(&c); in.name_len = CALLPROF_IDENT_STRING_MAX + 1;
    assert(!callprof_ident_lookup(&c, &in) && c.loss == CALLPROF_IDENT_LOSS_INPUT);
    puts("callprof identity: ok");
    return 0;
}

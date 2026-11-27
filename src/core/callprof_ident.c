/* AI-authored experimental identity cache; no VM or GC interaction. */
#ifndef BENDER_AMALG
#include "callprof_ident.h"
#endif
#ifdef BENDER_CALLPROF
#include <string.h>
#include <stdint.h>
static void ident_inc(uint64_t *value) { if (*value != UINT64_MAX) ++*value; }
static uint64_t ident_word(uint64_t h, uint32_t word) {
    unsigned i;
    for (i = 0; i < 4; i++) { h ^= (word >> (8 * i)) & 255u; h *= UINT64_C(1099511628211); }
    return h;
}
static uint64_t ident_fingerprint(const CallprofIdentInput *in) {
    uint64_t h = ident_word(UINT64_C(14695981039346656037), in->length);
    uint32_t i, last = in->length > 4 ? in->length - 4 : 0;
    for (i = 0; i < in->length && i < 4; i++) h = ident_word(h, in->words[i]);
    if (last < 4) last = 4;
    for (i = last; i < in->length; i++) h = ident_word(h, in->words[i]);
    return h;
}
static int ident_equal(const CallprofIdentKey *a, const CallprofIdentKey *b) {
    return a->name_present == b->name_present && a->source_present == b->source_present &&
        a->name_len == b->name_len && a->source_len == b->source_len &&
        a->line == b->line && a->length == b->length && a->fingerprint == b->fingerprint &&
        !memcmp(a->name, b->name, a->name_len) && !memcmp(a->source, b->source, a->source_len);
}
static uint32_t ident_fail(CallprofIdent *c, unsigned reason) {
    ident_inc(&c->dropped);
    if (reason != CALLPROF_IDENT_LOSS_INPUT) ident_inc(&c->overflow);
    c->loss |= reason;
    return CALLPROF_IDENT_NONE;
}
void callprof_ident_init(CallprofIdent *c) { memset(c, 0, sizeof(*c)); c->epoch = 1; }
int callprof_ident_invalidate(CallprofIdent *c) {
    if (c->loss) return 0;
    if (c->epoch == UINT64_MAX) { ident_fail(c, CALLPROF_IDENT_LOSS_EPOCH); return 0; }
    ++c->epoch;
    memset(c->slots, 0, sizeof(c->slots));
    return 1;
}
uint32_t callprof_ident_lookup(CallprofIdent *c, const CallprofIdentInput *in) {
    CallprofIdentKey key;
    uintptr_t address;
    size_t start, i, slot = CALLPROF_IDENT_CAPACITY;
    uint32_t id;
    if (c->loss) { ident_inc(&c->dropped); return CALLPROF_IDENT_NONE; }
    if (!in || !in->address || in->name_len > CALLPROF_IDENT_STRING_MAX ||
        in->source_len > CALLPROF_IDENT_STRING_MAX || (!in->name && in->name_len) ||
        (!in->source && in->source_len) || (!in->words && in->length)) return ident_fail(c, CALLPROF_IDENT_LOSS_INPUT);
    memset(&key, 0, sizeof(key));
    key.name_present = in->name != NULL; key.source_present = in->source != NULL;
    key.name_len = (uint16_t)in->name_len; key.source_len = (uint16_t)in->source_len;
    if (key.name_len) memcpy(key.name, in->name, key.name_len);
    if (key.source_len) memcpy(key.source, in->source, key.source_len);
    key.line = in->line; key.length = in->length;
    key.fingerprint = ident_fingerprint(in);
    address = (uintptr_t)in->address;
    start = (size_t)((address >> 3) % CALLPROF_IDENT_CAPACITY);
    for (i = 0; i < CALLPROF_IDENT_CAPACITY; i++) {
        size_t p = (start + i) % CALLPROF_IDENT_CAPACITY;
        if (!c->slots[p].occupied || c->slots[p].address == address) { slot = p; break; }
    }
    if (slot == CALLPROF_IDENT_CAPACITY) return ident_fail(c, CALLPROF_IDENT_LOSS_CAPACITY);
    if (c->slots[slot].occupied && ident_equal(&key, &c->keys[c->slots[slot].id - 1])) {
        return c->slots[slot].id;
    }
    for (id = 0; id < c->count; id++) if (ident_equal(&key, &c->keys[id])) break;
    if (id == c->count) {
        if (c->count == CALLPROF_IDENT_CAPACITY) return ident_fail(c, CALLPROF_IDENT_LOSS_KEYS);
        c->keys[c->count++] = key;
    }
    c->slots[slot].address = address; c->slots[slot].id = id + 1;
    c->slots[slot].occupied = 1;
    return id + 1;
}
#endif

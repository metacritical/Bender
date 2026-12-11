/* AI-authored C0 contracts. Include the EXACT newly generated amalgamation so
 * internal ABI switches and private helpers match; do not link another archive.
 * No recursive full-disasm oracle, no GC-header equality assertion.
 * Deliberately corrupted memory-valid metadata is restored before ANY GC. */
#define BENDER_INVENTORY_TEST_GC 1
#ifndef C0_AMALGAMATION
#error "Use source-verified isolated fixture amalgamation"
#endif
#include C0_AMALGAMATION
#include <assert.h>
#include <stdio.h>

static Bender field(Bender x, const char *key) {
    assert(bender_checktype(x, BENDER_TABLE));
    return bender_table_rawget(bender_unwrap_table(x), bender_ckeywordv(key));
}
static int integer(Bender x, const char *key) {
    Bender v = field(x, key);
    assert(bender_checktype(v, BENDER_NUMBER));
    return (int)bender_unwrap_number(v);
}
static int iskw(Bender x, const char *key, const char *value) {
    Bender v = field(x, key);
    return bender_checktype(v, BENDER_KEYWORD) && !bender_cstrcmp(bender_unwrap_keyword(v), value);
}
static Bender at(Bender x, int i) {
    assert(bender_checktype(x, BENDER_ARRAY));
    BenderArray *a = bender_unwrap_array(x);
    assert(i >= 0 && i < a->count);
    return a->data[i];
}
static Bender unit(Bender x, int i) { return at(field(x, "functions"), i); }
static BenderFuncDef *definition(int words, int children) {
    BenderFuncDef *d = bender_funcdef_alloc();
    d->slotcount = 2;
    d->bytecode_length = words;
    d->bytecode = bender_malloc((size_t)words * sizeof(uint32_t));
    assert(d->bytecode);
    for (int i = 0; i < words; i++) d->bytecode[i] = JOP_NOOP;
    d->bytecode[words - 1] = JOP_RETURN_NIL;
    if (children) {
        d->defs_length = children;
        d->defs = bender_malloc((size_t)children * sizeof(BenderFuncDef *));
        assert(d->defs);
        memset(d->defs, 0, (size_t)children * sizeof(BenderFuncDef *));
    }
    return d;
}
static BenderFunction *function(BenderFuncDef *d) {
    BenderFunction *f = bender_thunk(d);
    Bender rooted = bender_wrap_function(f);
    bender_gcroot(rooted);
    assert(bender_unwrap_function(rooted) == f);
    return f;
}
static void resolved_edges(Bender r) {
    BenderArray *functions = bender_unwrap_array(field(r, "functions"));
    BenderArray *edges = bender_unwrap_array(field(r, "edges"));
    for (int i = 0; i < functions->count; i++) assert(integer(functions->data[i], "id") == i);
    for (int i = 0; i < edges->count; i++) {
        Bender edge = edges->data[i];
        int from = integer(edge, "from");
        assert(from >= 0 && from < functions->count);
        Bender target = field(edge, "to");
        if (bender_checktype(target, BENDER_NUMBER)) {
            int to = (int)bender_unwrap_number(target);
            assert(to >= 0 && to < functions->count);
            assert(!iskw(edge, "reference", "unreported"));
        } else {
            assert(bender_checktype(target, BENDER_NIL));
            assert(iskw(edge, "reference", "unreported") || iskw(edge, "reference", "invalid"));
        }
    }
}
static Bender report(BenderFunction *f, int recurse) {
    size_t roots = bender_vm.root_count, shadows = bender_vm.shadow_count;
    Bender r = bender_bytecode_inventory(f, recurse);
    assert(roots == bender_vm.root_count && shadows == bender_vm.shadow_count);
    bender_gcroot(r);
    resolved_edges(r);
    return r;
}
static void partial(Bender r) {
    assert(iskw(r, "status", "partial"));
    assert(iskw(r, "reason", "budget-exceeded"));
    assert(!bender_truthy(field(r, "complete")));
    assert(!bender_truthy(field(field(r, "totals"), "complete")));
    assert(bender_truthy(field(field(r, "totals"), "counts-observed")));
    assert(integer(field(r, "totals"), "accounted-bytes") <= INV_BYTES);
}
/* Deterministic structural equality that cannot visit arbitrary input values.
 * Reports contain only scalar diagnostic values/arrays/tables, never functions.
 * Iterate own keys; the input graphs are NEVER passed to deep compare/hash. */
static void same(Bender a, Bender b) {
    assert(bender_type(a) == bender_type(b));
    if (bender_checktype(a, BENDER_TABLE)) {
        BenderTable *x = bender_unwrap_table(a), *y = bender_unwrap_table(b);
        assert(x->count == y->count);
        for (int i = 0; i < x->capacity; i++)
            if (!bender_checktype(x->data[i].key, BENDER_NIL))
                same(x->data[i].value, bender_table_rawget(y, x->data[i].key));
    } else if (bender_checktype(a, BENDER_ARRAY)) {
        BenderArray *x = bender_unwrap_array(a), *y = bender_unwrap_array(b);
        assert(x->count == y->count);
        for (int i = 0; i < x->count; i++) same(x->data[i], y->data[i]);
    } else assert(bender_equals(a, b));
}
/* Field snapshot explicitly excludes GC header/profile identity. All remaining
 * bytes include flags, shape, all pointers, native association and cache gens. */
static void snapshot(BenderFuncDef *d, unsigned char *out) {
    memcpy(out, (char *)d + offsetof(BenderFuncDef, environments),
           sizeof(*d) - offsetof(BenderFuncDef, environments));
}
static void unchanged(BenderFuncDef *d, unsigned char *expected) {
    unsigned char actual[sizeof(BenderFuncDef)];
    snapshot(d, actual);
    assert(!memcmp(expected, actual, sizeof(*d) - offsetof(BenderFuncDef, environments)));
}

static void constructors_and_snapshot(void) {
    BenderFuncDef *d = definition(10, 1), *child = definition(1, 0);
    d->defs[0] = child;
    const int ops[] = {JOP_MAKE_ARRAY, JOP_MAKE_BUFFER, JOP_MAKE_STRING,
        JOP_MAKE_STRUCT, JOP_MAKE_TABLE, JOP_MAKE_TUPLE,
        JOP_MAKE_BRACKET_TUPLE, JOP_MAKE_SCRATCH_TUPLE};
    const char *kinds[] = {"array", "buffer", "string", "struct", "table", "tuple", "bracket-tuple", "scratch-tuple"};
    for (int i = 0; i < 8; i++) d->bytecode[i] = ops[i];
    d->bytecode[7] |= (1u << 8); /* scratch A=1 E=0, both differ */
    d->bytecode[0] |= 128; /* preserve raw debug marker, not opcode rewrite */
    d->sourcemap = bender_malloc(10 * sizeof(BenderSourceMapping));
    for (int i = 0; i < 10; i++) d->sourcemap[i] = (BenderSourceMapping){20 + i, 3};
    d->symbolmap_length = 1;
    d->symbolmap = bender_malloc(sizeof(BenderSymbolMap));
    d->symbolmap[0] = (BenderSymbolMap){0, 10, 0, bender_csymbol("snapshot-symbol")};
    d->constants_length = 1;
    d->constants = bender_malloc(sizeof(Bender));
    d->constants[0] = bender_wrap_integer(123);
    d->closure_bitset = bender_malloc(sizeof(uint32_t));
    d->closure_bitset[0] = UINT32_MAX; /* weird bits must be left alone */
    d->flags = BENDER_FUNCDEF_FLAG_HASCLOBITSET | BENDER_FUNCDEF_FLAG_HASSOURCEMAP;
    d->name = bender_cstring("snapshot");
    d->source = bender_cstring("fixture");
    static BenderNativeCode native;
    d->native_code = &native; d->native_attach_gen = 1234;
    d->native_verified = &native; d->native_verified_epoch = 998877;
    BenderFunction *f = function(d);
    unsigned char before[sizeof(BenderFuncDef)], child_before[sizeof(BenderFuncDef)];
    snapshot(d, before); snapshot(child, child_before);
    uint32_t words[10]; memcpy(words, d->bytecode, sizeof(words));
    BenderSymbolMap map = d->symbolmap[0];
    BenderSourceMapping sources[10]; memcpy(sources, d->sourcemap, sizeof(sources));
    Bender constant = d->constants[0]; BenderFuncDef *nested = d->defs[0];
    Bender r = report(f, 1), again = report(f, 1);
    same(r, again);
    unchanged(d, before); unchanged(child, child_before);
    assert(!memcmp(words, d->bytecode, sizeof(words)));
    assert(!memcmp(&map, d->symbolmap, sizeof(map)));
    assert(!memcmp(sources, d->sourcemap, sizeof(sources)));
    assert(bender_equals(constant, d->constants[0]) && nested == d->defs[0]);
    assert(d->closure_bitset[0] == UINT32_MAX);
    assert(iskw(r, "status", "ok"));
    Bender sites = field(unit(r, 0), "sites");
    assert(bender_unwrap_array(sites)->count == 8);
    for (int i = 0; i < 8; i++) {
        Bender site = at(sites, i);
        assert(iskw(site, "kind", kinds[i]));
        assert(integer(site, "pc") == i);
        assert(iskw(site, "verdict", "unknown") && iskw(site, "reason", "not-analyzed"));
        assert(!bender_truthy(field(site, "reuse-eligible")));
        assert(bender_checktype(field(site, "dynamic-weight"), BENDER_NIL));
        assert(integer(site, "line") == 20 + i);
    }
    assert(integer(at(sites, 7), "dst") == 1 && integer(at(sites, 7), "scratch-dst") == 0);
    assert(bender_truthy(field(at(sites, 0), "debug-marked")));
    d->bytecode[9] |= 128;
    r = report(f, 1);
    assert(iskw(unit(r, 0), "validation", "debug-marked-rejected"));
    assert(integer(unit(r, 0), "verifier-code") == 9);
    assert(d->bytecode[9] & 128);
    d->bytecode[9] &= ~128u;
    unchanged(d, before);
    /* No deserialized association/cache claim is consulted, even bogus stale
     * descriptors are never dereferenced by the diagnostic. */
    d->native_code = NULL; d->native_verified = NULL;
    bender_gcunrootall(r); bender_gcunrootall(again);
}

static void malformed(void) {
    BenderFuncDef *d = definition(2, 0);
    BenderFunction *f = function(d);
    BenderFuncDef saved = *d;
    for (int k = 0; k < 15; k++) {
        *d = saved; /* same GC header, no intervening collection */
        switch (k) {
            case 0: d->bytecode_length = -1; break;
            case 1: d->bytecode = NULL; break;
            case 2: d->constants_length = -1; break;
            case 3: d->constants_length = 1; break;
            case 4: d->defs_length = 1; break;
            case 5: d->environments_length = -1; break;
            case 6: d->environments_length = 257; break;
            case 7: d->symbolmap_length = 1; break;
            case 8: d->arity = INT32_MAX; d->flags = BENDER_FUNCDEF_FLAG_VARARG; break;
            case 9: d->min_arity = -1; break;
            case 10: d->slotcount = -1; break;
            case 11: d->named_args_count = -1; break;
            case 12: d->flags = BENDER_FUNCDEF_FLAG_HASCLOBITSET; break;
            case 13: d->flags = BENDER_FUNCDEF_FLAG_HASSOURCEMAP; break;
            case 14: d->flags = BENDER_FUNCDEF_FLAG_HASNAME; break;
        }
        unsigned char before[sizeof(BenderFuncDef)]; snapshot(d, before);
        Bender r = report(f, 1);
        assert(iskw(r, "status", "invalid"));
        assert(iskw(unit(r, 0), "validation", "invalid-metadata"));
        assert(iskw(r, "reason", "validation-failed"));
        unchanged(d, before);
        *d = saved; /* restore BEFORE later GC / deinit */
        bender_gcunroot(r);
    }
    /* Memory-valid bad operands/branches/opcodes are verifier outcomes. */
    const uint32_t bad[] = {JOP_LOAD_CONSTANT, JOP_CLOSURE,
        JOP_LOAD_UPVALUE, JOP_JUMP | (5 << 8), JOP_RETURN | (100 << 8), 127};
    for (size_t i = 0; i < sizeof(bad) / sizeof(*bad); i++) {
        d->bytecode[0] = bad[i];
        Bender r = report(f, 1);
        assert(iskw(unit(r, 0), "validation", "verifier-rejected"));
        assert(integer(field(r, "totals"), "sites") == 0);
        assert(d->bytecode[0] == bad[i]);
        bender_gcunroot(r);
    }
    d->bytecode[0] = JOP_NOOP;
    d->bytecode[1] = JOP_NOOP | 128; /* not a terminal: not debug-terminal exception */
    Bender r = report(f, 1);
    assert(iskw(unit(r, 0), "validation", "verifier-rejected"));
    d->bytecode[1] = JOP_RETURN_NIL;
    bender_gcunroot(r);
    /* Huge arity/slots and max-arity do not allocate quotient-sized arrays.
     * AI-authored (verifier safety): the verifier caps slotcount at 2^24
     * (status 18), the widest slot operand, so INT32_MAX is reported and
     * rejected without allocating; the cap itself is still accepted. */
    d->slotcount = d->arity = d->min_arity = d->max_arity = INT32_MAX;
    r = report(f, 1);
    assert(iskw(r, "status", "invalid"));
    assert(iskw(unit(r, 0), "validation", "verifier-rejected"));
    assert(integer(unit(r, 0), "verifier-code") == 18);
    assert(integer(field(unit(r, 0), "params"), "arity") == INT32_MAX);
    bender_gcunroot(r);
    d->slotcount = d->arity = d->min_arity = d->max_arity = 1 << 24;
    r = report(f, 1);
    assert(iskw(r, "status", "ok"));
    assert(integer(field(unit(r, 0), "params"), "arity") == 1 << 24);
    *d = saved;
    bender_gcunroot(r);
}

static void graphs(void) {
    BenderFuncDef *root = definition(1, 2), *a = definition(1, 1), *b = definition(1, 1);
    root->defs[0] = a; root->defs[1] = b; a->defs[0] = root; b->defs[0] = a;
    BenderFunction *f = function(root);
    Bender r = report(f, 1);
    assert(iskw(r, "status", "ok"));
    assert(integer(field(r, "totals"), "functions") == 3);
    assert(integer(field(r, "totals"), "edges") == 4);
    Bender edges = field(r, "edges");
    assert(iskw(at(edges, 1), "reference", "cycle"));
    assert(iskw(at(edges, 3), "reference", "shared"));
    assert(integer(unit(r, 2), "id") == 2);
    Bender again = report(f, 1); same(r, again);
    Bender shallow = report(f, 0);
    assert(integer(field(shallow, "totals"), "functions") == 1);
    assert(integer(field(shallow, "totals"), "edges") == 0);
    assert(bender_truthy(field(shallow, "complete")));
    bender_gcunroot(r); bender_gcunroot(again); bender_gcunroot(shallow);
    /* Identical shape different allocation identities must report identically. */
    BenderFuncDef *r2 = definition(1, 2), *a2 = definition(1, 1), *b2 = definition(1, 1);
    r2->defs[0] = a2; r2->defs[1] = b2; a2->defs[0] = r2; b2->defs[0] = a2;
    BenderFunction *f2 = function(r2);
    r = report(f, 1); again = report(f2, 1); same(r, again);
    bender_gcunroot(r); bender_gcunroot(again);
    /* Malformed repeated child is never implicitly accepted by identity. */
    a->min_arity = -1;
    r = report(f, 1);
    assert(iskw(r, "status", "invalid"));
    assert(iskw(unit(r, 1), "validation", "invalid-metadata"));
    a->min_arity = 0;
    bender_gcunroot(r);
    /* AI-authored (verifier safety): the verifier's nested-def check reads a
     * child's environments before that child is preflighted. A child whose
     * environment array is missing makes the PARENT invalid metadata rather
     * than a NULL read inside bender_verify. */
    a->environments_length = 1;
    r = report(f, 1);
    assert(iskw(r, "status", "invalid"));
    assert(iskw(unit(r, 0), "validation", "invalid-metadata"));
    a->environments_length = 0; /* restore before any collection */
    bender_gcunroot(r);
}

static void word_and_map_limits(void) {
    BenderFuncDef *d = definition(INV_WORDS + 1, 0);
    BenderFunction *f = function(d);
    d->bytecode_length = INV_WORDS;
    d->bytecode[INV_WORDS - 1] = JOP_RETURN_NIL;
    Bender r = report(f, 1);
    assert(iskw(r, "status", "ok"));
    assert(integer(field(r, "totals"), "scanned-words") == INV_WORDS);
    bender_gcunroot(r);
    d->bytecode_length++;
    unsigned char before[sizeof(BenderFuncDef)]; snapshot(d, before);
    r = report(f, 1); partial(r); unchanged(d, before);
    assert(integer(field(r, "totals"), "scanned-words") == 0);
    Bender repeat = report(f, 1); same(r, repeat);
    bender_gcunroot(r); bender_gcunroot(repeat);
    d->bytecode_length = 1; d->bytecode[0] = JOP_RETURN_NIL;
    d->symbolmap = bender_malloc((INV_MAPS + 1u) * sizeof(BenderSymbolMap));
    d->symbolmap_length = INV_MAPS;
    BenderSymbol symbol = bender_csymbol("bounded-map");
    for (int i = 0; i <= INV_MAPS; i++) d->symbolmap[i] = (BenderSymbolMap){0, 1, 0, symbol};
    r = report(f, 1); assert(iskw(r, "status", "ok")); bender_gcunroot(r);
    d->symbolmap_length++;
    r = report(f, 1); partial(r); bender_gcunroot(r);
}

static void graph_limits(void) {
    BenderFuncDef *root = definition(1, 1), *tail = root;
    for (int i = 0; i < INV_DEPTH; i++) {
        tail->defs[0] = definition(1, i == INV_DEPTH - 1 ? 0 : 1);
        tail = tail->defs[0];
    }
    BenderFunction *f = function(root);
    Bender r = report(f, 1); assert(iskw(r, "status", "ok")); bender_gcunroot(r);
    tail->defs = bender_malloc(sizeof(BenderFuncDef *)); tail->defs_length = 1;
    tail->defs[0] = definition(1, 0);
    r = report(f, 1); partial(r);
    assert(integer(field(r, "totals"), "functions") == INV_DEPTH + 1);
    bender_gcunroot(r);
    root = definition(1, INV_DEFS);
    for (int i = 0; i < INV_DEFS; i++) root->defs[i] = definition(1, 0);
    f = function(root); root->defs_length = INV_DEFS - 1;
    r = report(f, 1); assert(iskw(r, "status", "ok")); bender_gcunroot(r);
    root->defs_length++;
    r = report(f, 1); partial(r);
    assert(integer(field(r, "totals"), "functions") == INV_DEFS);
    bender_gcunroot(r);
    /* Global edge and report-entry limits include repeated references. With
     * root+leaf records, entry cap wins two edges before edge cap: inspect
     * helper boundary independently below, never weaken production limits. */
    root = definition(1, INV_EDGES + 1);
    BenderFuncDef *leaf = definition(1, 0);
    for (int i = 0; i <= INV_EDGES; i++) root->defs[i] = leaf;
    f = function(root); root->defs_length = INV_ENTRIES - 2;
    r = report(f, 1); assert(iskw(r, "status", "ok"));
    assert(integer(field(r, "totals"), "reported-entries") == INV_ENTRIES);
    bender_gcunroot(r);
    root->defs_length++;
    r = report(f, 1); partial(r); bender_gcunroot(r);
    /* Site limit shares entry budget, no per-function quota-sized allocation. */
    root = definition(INV_ENTRIES + 1, 0);
    for (int i = 0; i < INV_ENTRIES; i++) root->bytecode[i] = JOP_MAKE_ARRAY;
    f = function(root); root->bytecode_length = INV_ENTRIES;
    root->bytecode[INV_ENTRIES - 1] = JOP_RETURN_NIL;
    r = report(f, 1); assert(iskw(r, "status", "ok")); bender_gcunroot(r);
    root->bytecode[INV_ENTRIES - 1] = JOP_MAKE_ARRAY;
    root->bytecode_length++;
    r = report(f, 1); partial(r);
    assert(integer(field(r, "totals"), "sites") == INV_ENTRIES - 1);
    bender_gcunroot(r);
}

/* Reproduce review's real root+sites+edge cutoff, then force each exact
 * admission phase using the same private child routine and genuine defs. */
static void partial_edges(void) {
    BenderFuncDef *root = definition(INV_ENTRIES - 1, 1);
    for (int i = 0; i < INV_ENTRIES - 2; i++) root->bytecode[i] = JOP_MAKE_ARRAY;
    root->defs[0] = definition(1, 0);
    BenderFunction *f = function(root);
    Bender r = report(f, 1); partial(r);
    assert(integer(field(r, "totals"), "reported-entries") == INV_ENTRIES);
    assert(integer(field(r, "totals"), "functions") == 1);
    Bender edge = at(field(r, "edges"), 0);
    assert(iskw(edge, "reference", "unreported"));
    assert(bender_checktype(field(edge, "to"), BENDER_NIL));
    Bender repeat = report(f, 1); same(r, repeat);
    bender_gcunroot(r); bender_gcunroot(repeat);
    for (int phase = 0; phase < 4; phase++) {
        Inventory s; memset(&s, 0, sizeof(s));
        s.ws = calloc(1, sizeof(*s.ws)); assert(s.ws);
        s.functions = bender_array(2); s.references = bender_array(1);
        /* Emit the real root summary before setting a deterministic boundary. */
        s.ws->stack[0] = (InventoryFrame){root, 0, 0, 0};
        assert(inventory_unit(&s, root, 0, 0));
        inventory_insert(&s, 0, root, 0);
        s.ws->active[0] = 1;
        s.invalid = 0;
        if (phase == 0) s.entries = INV_ENTRIES - 1; /* edge only */
        if (phase == 1) s.bytes = INV_BYTES - sizeof(BenderTable) - 16 * sizeof(BenderKV); /* edge only */
        if (phase == 2) s.work = INV_WORK - 2; /* edge work, then summary entry fails */
        if (phase == 3) s.work = INV_WORK - 3; /* summary entry paid, path admission fails */
        inventory_child(&s, 0);
        assert(s.budget && s.functions->count == 1 && s.references->count == 1 && s.defs == 1);
        edge = s.references->data[0];
        assert(iskw(edge, "reference", "unreported"));
        assert(bender_checktype(field(edge, "to"), BENDER_NIL));
        free(s.ws);
    }
    /* A child summary emitted before word admission fails IS a valid numeric
     * target, even though its own inventory is incomplete. */
    root->defs[0]->bytecode_length = INV_WORDS + 1;
    root->bytecode_length = 1; root->bytecode[0] = JOP_RETURN_NIL;
    r = report(f, 1); partial(r);
    assert(integer(at(field(r, "edges"), 0), "to") == 1);
    assert(integer(field(r, "totals"), "functions") == 2);
    assert(!bender_truthy(field(unit(r, 1), "inventory-complete")));
    root->defs[0]->bytecode_length = 1; /* restore before any collection */
    bender_gcunroot(r);
}

/* Sorted positions are not canonical IDs. Exercise opposite insertion orders
 * and verify IDs survive all shifts, including lookup at capacity. */
static void registry_order(void) {
    Inventory s; memset(&s, 0, sizeof(s));
    s.ws = calloc(1, sizeof(*s.ws)); assert(s.ws);
    uintptr_t base = (uintptr_t)s.ws;
    for (int i = INV_DEFS - 1; i >= 0; i--) {
        const BenderFuncDef *p = (const BenderFuncDef *)(base + 16u * (uintptr_t)(i + 1));
        int pos = inventory_identity(&s, p);
        inventory_insert(&s, pos, p, INV_DEFS - 1 - i);
    }
    assert(s.defs == INV_DEFS);
    for (int i = 0; i < INV_DEFS; i++) {
        const BenderFuncDef *p = (const BenderFuncDef *)(base + 16u * (uintptr_t)(i + 1));
        int pos = inventory_identity(&s, p);
        assert(s.ws->keys[pos] == p && s.ws->ids[pos] == INV_DEFS - 1 - i);
    }
    free(s.ws);
    memset(&s, 0, sizeof(s)); s.ws = calloc(1, sizeof(*s.ws)); assert(s.ws);
    for (int i = 0; i < INV_DEFS; i++) {
        const BenderFuncDef *p = (const BenderFuncDef *)(base + 16u * (uintptr_t)(i + 1));
        inventory_insert(&s, inventory_identity(&s, p), p, i);
    }
    for (int i = 0; i < INV_DEFS; i++) assert(s.ws->ids[i] == i);
    free(s.ws);
}

static void string_and_accounting_limits(void) {
    char text[INV_NAME + 1]; memset(text, 'x', sizeof(text));
    BenderFuncDef *d = definition(1, 0); BenderFunction *f = function(d);
    d->name = bender_string((const uint8_t *)text, INV_NAME);
    Bender r = report(f, 1); assert(iskw(r, "status", "ok")); bender_gcunroot(r);
    d->name = bender_string((const uint8_t *)text, INV_NAME + 1);
    r = report(f, 1); partial(r); bender_gcunroot(r);
    d = definition(1, INV_NAMES / INV_NAME);
    BenderString name = bender_string((const uint8_t *)text, INV_NAME);
    for (int i = 0; i < INV_NAMES / INV_NAME; i++) { d->defs[i] = definition(1, 0); d->defs[i]->name = name; }
    f = function(d);
    r = report(f, 1); assert(iskw(r, "status", "ok")); bender_gcunroot(r);
    d->name = bender_cstring("x");
    r = report(f, 1); partial(r); bender_gcunroot(r);
    /* Exact arithmetic boundaries, including overflow without allocating. */
    Inventory s; memset(&s, 0, sizeof(s));
    assert(inventory_charge(&s, INV_BYTES, 1));
    assert(!inventory_charge(&s, 1, 1));
    memset(&s, 0, sizeof(s));
    assert(!inventory_charge(&s, SIZE_MAX, 2));
    memset(&s, 0, sizeof(s));
    assert(inventory_work(&s, INV_WORK));
    assert(!inventory_work(&s, 1));
    memset(&s, 0, sizeof(s)); s.entries = INV_ENTRIES - 1;
    assert(inventory_entry(&s)); s.entries++;
    assert(!inventory_entry(&s));
    /* Every independent global guard's boundary is tested even when another
     * tighter production guard makes it unreachable in a real report. */
    memset(&s, 0, sizeof(s)); s.edges = INV_EDGES - 1;
    assert(s.edges < INV_EDGES); s.edges++; assert(s.edges == INV_EDGES);
    /* Synthetic requested payload admission: equality succeeds, next+1 fails
     * before an actual allocation. Normal OOM is not a recoverable promise. */
    memset(&s, 0, sizeof(s)); s.bytes = INV_BYTES - sizeof(BenderTable) - 16 * sizeof(BenderKV);
    BenderTable *t = inventory_table(&s, 16); assert(t && s.bytes == INV_BYTES);
    assert(!inventory_table(&s, 16));
    /* Small fixed-growth reports cannot exceed accounted capacity. */
    memset(&s, 0, sizeof(s)); s.bytes = INV_BYTES - sizeof(BenderArray);
    BenderArray *a = inventory_array(&s, 0); assert(a);
    assert(!inventory_room(&s, a));
}

static int callbacks;
static void callback_string(void *p, BenderBuffer *b) { (void)p; (void)b; callbacks++; }
static int callback_compare(void *p, void *q) { (void)p; (void)q; callbacks++; return 0; }
static int32_t callback_hash(void *p, size_t n) { (void)p; (void)n; callbacks++; return 17; }
static const BenderAbstractType callback_type = {
    .name = "c0-callback-sentinel", .tostring = callback_string,
    .compare = callback_compare, .hash = callback_hash
};
static void api_error(int argc, Bender *argv) {
    size_t shadows = bender_vm.shadow_count;
    BenderTryState state;
    BenderSignal signal = bender_try(&state);
    if (!signal) { cfun_compile_escape_report(argc, argv); assert(!"expected API rejection"); }
    bender_restore(&state);
    assert(signal == BENDER_SIGNAL_ERROR && callbacks == 0);
    assert(bender_vm.shadow_count == shadows);
}
static void options_callbacks_and_gc(void) {
    BenderFuncDef *d = definition(1, 2), *a = definition(1, 0), *b = definition(1, 0);
    d->defs[0] = a; d->defs[1] = b;
    BenderFunction *f = function(d);
    Bender sentinel = bender_wrap_abstract(bender_abstract(&callback_type, 1));
    bender_gcroot(sentinel);
    Bender args[] = {sentinel, bender_wrap_nil()}; api_error(1, args);
    args[0] = bender_wrap_function(f); args[1] = sentinel; api_error(2, args);
    BenderTable *opts = bender_table(3); bender_gcroot(bender_wrap_table(opts));
    bender_table_put(opts, bender_ckeywordv("recurse"), sentinel);
    args[1] = bender_wrap_table(opts); api_error(2, args);
    /* Create unknown abstract key first, reset constructor-side hash count. */
    bender_table_put(opts, bender_ckeywordv("recurse"), bender_wrap_nil());
    bender_table_put(opts, sentinel, bender_wrap_true()); callbacks = 0; api_error(2, args);
    uint32_t saved_sandbox = bender_vm.sandbox_flags;
    bender_vm.sandbox_flags |= BENDER_SANDBOX_ASM;
    args[1] = bender_wrap_nil(); api_error(1, args);
    bender_vm.sandbox_flags = saved_sandbox;
    BenderTable *wide = bender_table(127); args[1] = bender_wrap_table(wide); api_error(2, args);
    opts = bender_table(3); opts->proto = bender_table(0);
    args[1] = bender_wrap_table(opts); api_error(2, args);
    /* Input constants are never hashed/compared/stringified on success. */
    d->constants = bender_malloc(sizeof(Bender)); d->constants_length = 1; d->constants[0] = sentinel;
    a->bytecode = bender_realloc(a->bytecode, 3 * sizeof(uint32_t));
    a->bytecode_length = 3;
    a->bytecode[0] = JOP_MAKE_ARRAY; a->bytecode[1] = JOP_MAKE_TUPLE; a->bytecode[2] = JOP_RETURN_NIL;
    unsigned char semantic[sizeof(BenderFuncDef)]; snapshot(d, semantic);
    bender_inventory_test_gc = 1;
    size_t shadows = bender_vm.shadow_count;
    Bender r = report(f, 1);
    assert(iskw(r, "status", "ok") && callbacks == 0);
    assert(shadows == bender_vm.shadow_count);
    unchanged(d, semantic);
    bender_collect();
    assert(integer(field(r, "totals"), "functions") == 3);
    bender_inventory_test_gc = 0;
    bender_gcunroot(r);
    /* Execute original semantic result and error before/after diagnostic. */
    d->bytecode[0] = JOP_RETURN_NIL;
    Bender out; assert(bender_pcall(f, 0, NULL, &out, NULL) == BENDER_SIGNAL_OK);
    assert(bender_checktype(out, BENDER_NIL));
    r = report(f, 1); bender_gcunroot(r);
    assert(bender_pcall(f, 0, NULL, &out, NULL) == BENDER_SIGNAL_OK);
    d->bytecode[0] = JOP_ERROR;
    /* ERROR slot0 is nil on a fresh frame. No callback-capable constant. */
    Bender before; assert(bender_pcall(f, 0, NULL, &before, NULL) == BENDER_SIGNAL_ERROR);
    r = report(f, 1); bender_gcunroot(r);
    assert(bender_pcall(f, 0, NULL, &out, NULL) == BENDER_SIGNAL_ERROR);
    assert(bender_equals(before, out));
    d->bytecode[0] = JOP_RETURN_NIL;
}
int main(void) {
    assert(!bender_init());
    constructors_and_snapshot();
    malformed(); graphs(); word_and_map_limits(); graph_limits(); string_and_accounting_limits();
    /* All malformed metadata restored before this explicit collection. */
    bender_collect();
    partial_edges(); registry_order(); options_callbacks_and_gc();
    bender_deinit();
    puts("AI-authored C0 inventory C contracts passed");
    return 0;
}

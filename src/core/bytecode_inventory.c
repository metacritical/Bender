/*
* Copyright (c) 2026 Calvin Rose
*
* Permission is hereby granted, free of charge, to any person obtaining a copy
* of this software and associated documentation files (the "Software"), to
* deal in the Software without restriction, including without limitation the
* rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
* sell copies of the Software, and to permit persons to whom the Software is
* furnished to do so, subject to the following conditions:
*
* The above copyright notice and this permission notice shall be included in
* all copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
* AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
* LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
* FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
* IN THE SOFTWARE.
*/

/* AI-authored module split: bounded C0 bytecode inventory diagnostic
 * (bender_bytecode_inventory). Moved verbatim from src/core/bytecode.c
 * (behavior-preserving refactor); see docs/internals/bytecode-module-map.md. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "compile.h"
#include "gc.h"
#include "util.h"
#include "vector.h"
#endif

/* AI-authored C0 inventory. Diagnostic facts only, never an escape proof.
 * Requested allocation payload is bounded, not allocator/GC resident memory.
 * No user values are used as map keys, hashed, compared, or formatted here. */
#define INV_BYTES ((size_t)16777216)
#define INV_WORDS 65536
#define INV_ENTRIES 16384
#define INV_DEFS 4096
#define INV_EDGES 16384
#define INV_DEPTH 128
#define INV_MAPS 65536
#define INV_NAMES 65536
#define INV_NAME 256
#define INV_WORK 2097152
#define INV_RESERVE ((size_t)65536)
#ifdef BENDER_INVENTORY_TEST_GC
static int bender_inventory_test_gc;
#endif

typedef struct {
    const BenderFuncDef *def;
    int32_t id, next, index;
} InventoryFrame;

typedef struct {
    const BenderFuncDef *keys[INV_DEFS];
    int32_t ids[INV_DEFS];
    uint8_t active[INV_DEFS];
    InventoryFrame stack[INV_DEPTH + 1];
} InventoryWorkspace;

typedef struct {
    size_t bytes;
    int32_t words, entries, defs, edges, maps, names, work, sites;
    int budget, invalid;
    InventoryWorkspace *ws;
    BenderArray *functions, *references;
} Inventory;

/* A charge is committed only after every bound is checked. */
static int inventory_charge(Inventory *s, size_t count, size_t width) {
    if (width && count > (SIZE_MAX / width)) { s->budget = 1; return 0; }
    size_t bytes = count * width;
    if (bytes > INV_BYTES || s->bytes > INV_BYTES - bytes) {
        s->budget = 1;
        return 0;
    }
    s->bytes += bytes;
    return 1;
}

static int inventory_work(Inventory *s, int32_t count) {
    if (count < 0 || count > INV_WORK - s->work) { s->budget = 1; return 0; }
    s->work += count;
    return 1;
}

static int inventory_entry(Inventory *s) {
    if (s->entries == INV_ENTRIES || !inventory_work(s, 1)) { s->budget = 1; return 0; }
    return 1;
}

static void inventory_put(BenderTable *t, const char *key, Bender x) {
    bender_table_put(t, bender_ckeywordv(key), x);
}
static void inventory_int(BenderTable *t, const char *key, int32_t x) {
    inventory_put(t, key, bender_wrap_integer(x));
}
static void inventory_kw(BenderTable *t, const char *key, const char *x) {
    inventory_put(t, key, bender_ckeywordv(x));
}
static void inventory_bool(BenderTable *t, const char *key, int x) {
    inventory_put(t, key, bender_wrap_boolean(x));
}

/* Capacity is a power of two and > 2 * maximum fields. No rehash occurs.
 * Terminal/root maps are paid from INV_RESERVE, not allocated on exhaustion. */
static BenderTable *inventory_table(Inventory *s, int32_t capacity) {
    if (!inventory_charge(s, 1, sizeof(BenderTable)) ||
            !inventory_charge(s, (size_t)capacity, sizeof(BenderKV))) return NULL;
    /* table() rounds even powers of two up once: pass capacity - 1. */
    return bender_table(capacity - 1);
}

static BenderArray *inventory_array(Inventory *s, int32_t capacity) {
    if (!inventory_charge(s, 1, sizeof(BenderArray)) ||
            !inventory_charge(s, (size_t)capacity, sizeof(Bender))) return NULL;
    return bender_array(capacity);
}

static int inventory_room(Inventory *s, BenderArray *a) {
    if (a->count < a->capacity) return 1;
    int32_t capacity = a->capacity ? 2 * a->capacity : 4;
    if (!inventory_charge(s, (size_t)capacity, sizeof(Bender))) return 0;
    bender_array_ensure(a, capacity, 1);
    return 1;
}

/* Scalar/pointer presence only: this is not a backing-store certificate.
 * Never reads closure bitsets/constants/environments or child elements. */
static int inventory_preflight(const BenderFuncDef *d) {
    if (!d || d->slotcount < 0 || d->arity < 0 || d->min_arity < 0 ||
            d->max_arity < d->arity || d->min_arity > d->arity ||
            d->constants_length < 0 || d->bytecode_length <= 0 ||
            d->environments_length < 0 || d->environments_length > 256 ||
            d->defs_length < 0 || d->symbolmap_length < 0 ||
            d->named_args_count < 0 ||
            (int64_t)d->arity + !!(d->flags & BENDER_FUNCDEF_FLAG_VARARG) > d->slotcount)
        return 0;
    if (!d->bytecode || (d->constants_length && !d->constants) ||
            (d->defs_length && !d->defs) ||
            (d->environments_length && !d->environments) ||
            (d->symbolmap_length && !d->symbolmap)) return 0;
    if (((d->flags & BENDER_FUNCDEF_FLAG_HASSOURCEMAP) && !d->sourcemap) ||
            ((d->flags & BENDER_FUNCDEF_FLAG_HASSYMBOLMAP) && !d->symbolmap) ||
            ((d->flags & BENDER_FUNCDEF_FLAG_HASNAME) && !d->name) ||
            ((d->flags & BENDER_FUNCDEF_FLAG_HASSOURCE) && !d->source) ||
            ((d->flags & BENDER_FUNCDEF_FLAG_HASCLOBITSET) && !d->closure_bitset)) return 0;
    return 1;
}

static const char *inventory_kind(int32_t op) {
    switch (op) {
        case JOP_MAKE_ARRAY: return "array";
        case JOP_MAKE_BUFFER: return "buffer";
        case JOP_MAKE_STRING: return "string";
        case JOP_MAKE_STRUCT: return "struct";
        case JOP_MAKE_TABLE: return "table";
        case JOP_MAKE_TUPLE: return "tuple";
        case JOP_MAKE_BRACKET_TUPLE: return "bracket-tuple";
        case JOP_MAKE_SCRATCH_TUPLE: return "scratch-tuple";
        default: return NULL;
    }
}

/* Sorted internal identities, never Bender hashing/comparison or serialized
 * addresses. <=13 comparisons/lookup; <=8386560 pair moves over all inserts.
 * Address-dependent CPU work never changes deterministic semantic budgets. */
static int32_t inventory_identity(Inventory *s, const BenderFuncDef *d) {
    int32_t low = 0, high = s->defs;
    while (low < high) {
        int32_t mid = low + (high - low) / 2;
        if ((uintptr_t)s->ws->keys[mid] < (uintptr_t)d) low = mid + 1;
        else high = mid;
    }
    return low;
}

static void inventory_insert(Inventory *s, int32_t at, const BenderFuncDef *d, int32_t id) {
    size_t count = (size_t)(s->defs - at);
    memmove(s->ws->keys + at + 1, s->ws->keys + at, count * sizeof(*s->ws->keys));
    memmove(s->ws->ids + at + 1, s->ws->ids + at, count * sizeof(*s->ws->ids));
    s->ws->keys[at] = d;
    s->ws->ids[at] = id;
    s->defs++;
}

static int inventory_names(Inventory *s, const BenderFuncDef *d) {
    int32_t n = d->name ? bender_string_length(d->name) : 0;
    int32_t p = d->source ? bender_string_length(d->source) : 0;
    if (n < 0 || p < 0 || n > INV_NAME || p > INV_NAME || n + p > INV_NAMES - s->names) {
        s->budget = 1;
        return 0;
    }
    s->names += n + p;
    return 1;
}

static int inventory_site(Inventory *s, BenderArray *sites, const BenderFuncDef *d, int32_t pc) {
    uint32_t word = d->bytecode[pc];
    int32_t op = word & 127;
    const char *kind = inventory_kind(op);
    if (!kind) return 1;
    if (!inventory_entry(s) || !inventory_room(s, sites)) return 0;
    BenderTable *site = inventory_table(s, 32);
    if (!site) return 0;
    inventory_int(site, "pc", pc);
    inventory_put(site, "raw-word", bender_wrap_number((double)word));
    inventory_int(site, "opcode", op);
    inventory_bool(site, "debug-marked", word & 128);
    inventory_int(site, "dst", op == JOP_MAKE_SCRATCH_TUPLE ? (word >> 8) & 255 : word >> 8);
    if (op == JOP_MAKE_SCRATCH_TUPLE) inventory_int(site, "scratch-dst", word >> 16);
    if (d->sourcemap) {
        inventory_int(site, "line", d->sourcemap[pc].line);
        inventory_int(site, "column", d->sourcemap[pc].column);
    }
    inventory_kw(site, "kind", kind);
    const char *category = op == JOP_MAKE_SCRATCH_TUPLE ? "preexisting-scratch" :
        (op == JOP_MAKE_BUFFER || op == JOP_MAKE_STRING || op == JOP_MAKE_TABLE) ? "unsupported" : "constructor";
    inventory_kw(site, "category", category);
    inventory_kw(site, "verdict", "unknown");
    inventory_kw(site, "reason", "not-analyzed");
    inventory_bool(site, "reuse-eligible", 0);
    /* Tables represent absent/nil identically; no weight is computed. */
    inventory_kw(site, "storage", "unchanged");
    bender_array_push(sites, bender_wrap_table(site));
    s->sites++;
    s->entries++;
#ifdef BENDER_INVENTORY_TEST_GC
    if (bender_inventory_test_gc) bender_collect();
#endif
    return 1;
}

/* Admit and inventory one unique unit before descending. Never size by slots,
 * arity, child count, constant count or bitset quotient. */
static int inventory_unit(Inventory *s, const BenderFuncDef *d, int32_t depth, int valid) {
    if (!inventory_entry(s) || !inventory_room(s, s->functions)) return 0;
    BenderTable *unit = inventory_table(s, 64);
    BenderTable *capture = inventory_table(s, 32);
    BenderTable *params = inventory_table(s, 16);
    BenderArray *sites = inventory_array(s, 0);
    BenderArray *path = inventory_array(s, depth);
    if (!unit || !capture || !params || !sites || !path) return 0;
    if (!inventory_work(s, depth + 1)) return 0;
    for (int32_t i = 1; i <= depth; i++) bender_array_push(path, bender_wrap_integer(s->ws->stack[i].index));
    inventory_int(unit, "id", s->ws->stack[depth].id);
    inventory_put(unit, "path", bender_wrap_array(path));
    inventory_put(unit, "sites", bender_wrap_array(sites));
    inventory_put(unit, "capture", bender_wrap_table(capture));
    inventory_put(unit, "params", bender_wrap_table(params));
    bender_array_push(s->functions, bender_wrap_table(unit));
    s->entries++;
    inventory_bool(unit, "inventory-complete", 0);
    inventory_kw(unit, "validation", "invalid-metadata");
    inventory_kw(capture, "immutability", "unknown");
    inventory_kw(capture, "shape", "structural-only");
    inventory_kw(params, "retention", "unknown");
    inventory_kw(params, "reason", "not-analyzed");
    if (!d || !valid) { s->invalid = 1; return 1; }
    inventory_int(unit, "arity", d->arity);
    inventory_int(unit, "min-arity", d->min_arity);
    inventory_int(unit, "max-arity", d->max_arity);
    inventory_int(unit, "slots", d->slotcount);
    inventory_int(unit, "wordcount", d->bytecode_length);
    inventory_int(unit, "flags", d->flags);
    inventory_int(params, "arity", d->arity);
    inventory_int(params, "min-arity", d->min_arity);
    inventory_int(params, "max-arity", d->max_arity);
    inventory_kw(params, "retention", "unknown");
    inventory_kw(params, "reason", "not-analyzed");
    inventory_kw(capture, "immutability", "unknown");
    inventory_kw(capture, "shape", "structural-only");
    inventory_bool(capture, "needs-env", d->flags & BENDER_FUNCDEF_FLAG_NEEDSENV);
    inventory_int(capture, "outer-env-count", d->environments_length);
    inventory_kw(unit, "validation", "not-checked");
    if (!inventory_names(s, d)) return 0;
    if (d->name) inventory_put(unit, "name", bender_wrap_string(d->name));
    if (d->source) inventory_put(unit, "source", bender_wrap_string(d->source));
    /* Bound every verifier loop before calling the read-only, partial verifier.
     * constants and envs are only indexed against scalar lengths, but
     * AI-authored (verifier safety): the nested-def check also reads
     * defs[k] and each child's environments[0 .. environments_length). The
     * children are preflighted only after this unit, so check here that
     * those pointers and lengths can be read, and charge the reads. */
    if (d->bytecode_length > INV_WORDS - s->words ||
            d->symbolmap_length > INV_MAPS - s->maps) { s->budget = 1; return 0; }
    if (!inventory_work(s, d->defs_length)) return 0;
    int32_t child_envs = 0;
    for (int32_t k = 0; k < d->defs_length; k++) {
        const BenderFuncDef *c = d->defs[k];
        if (!c || c->environments_length < 0 || c->environments_length > 256 ||
                (c->environments_length && !c->environments)) {
            inventory_kw(unit, "validation", "invalid-metadata");
            s->invalid = 1;
            return 1;
        }
        child_envs += c->environments_length;
        if (child_envs > INV_WORK) { s->budget = 1; return 0; }
    }
    if (!inventory_work(s, child_envs)) return 0;
    if (!inventory_work(s, 2 * d->bytecode_length + d->symbolmap_length)) return 0;
    s->words += d->bytecode_length;
    s->maps += d->symbolmap_length;
    int code = bender_verify((BenderFuncDef *)d);
    inventory_int(unit, "verifier-code", code);
    uint32_t terminal = d->bytecode[d->bytecode_length - 1];
    int32_t lastop = terminal & 127;
    int debug_terminal = code == 9 && (terminal & 128) &&
        (lastop == JOP_RETURN || lastop == JOP_RETURN_NIL || lastop == JOP_JUMP ||
         lastop == JOP_ERROR || lastop == JOP_TAILCALL);
    inventory_kw(unit, "validation", !code ? "accepted" : debug_terminal ? "debug-marked-rejected" : "verifier-rejected");
    if (code && !debug_terminal) { s->invalid = 1; return 1; }
    /* Code9 precedes verifier's symbolmap validation, so a debug rejection is
     * never promoted to accepted or a graph validity certificate. */
    if (code) s->invalid = 1;
    int32_t closures = 0, writes = 0;
    for (int32_t pc = 0; pc < d->bytecode_length; pc++) {
        int32_t op = d->bytecode[pc] & 127;
        closures += op == JOP_CLOSURE;
        writes += op == JOP_SET_UPVALUE;
        if (!inventory_site(s, sites, d, pc)) return 0;
    }
    inventory_int(capture, "closure-op-count", closures);
    inventory_int(capture, "write-upvalue-count", writes);
    inventory_bool(unit, "inventory-complete", 1);
    return 1;
}

static void inventory_limits(BenderTable *t) {
    inventory_int(t, "accounted-bytes", (int32_t)INV_BYTES);
    inventory_int(t, "scanned-words", INV_WORDS);
    inventory_int(t, "reported-entries", INV_ENTRIES);
    inventory_int(t, "unique-funcdefs", INV_DEFS);
    inventory_int(t, "def-edges", INV_EDGES);
    inventory_int(t, "depth", INV_DEPTH);
    inventory_int(t, "symbolmap-entries", INV_MAPS);
    inventory_int(t, "name-bytes", INV_NAME);
    inventory_int(t, "diagnostic-string-bytes", INV_NAMES);
    inventory_int(t, "options-buckets", 64);
    inventory_int(t, "work-units", INV_WORK);
}

/* Emit one child occurrence, then enter a new unique unit if present.
 * All IDs are canonical IDs; sorted registry positions never escape lookup. */
static int32_t inventory_child(Inventory *s, int32_t depth) {
    InventoryFrame *frame = s->ws->stack + depth;
    if (s->edges == INV_EDGES || !inventory_work(s, 1)) { s->budget = 1; return depth; }
    int32_t index = frame->next++;
    const BenderFuncDef *child = frame->def->defs[index];
    int valid = inventory_preflight(child); /* even shared occurrences */
    int32_t bucket = child ? inventory_identity(s, child) : -1;
    int shared = bucket >= 0 && bucket < s->defs && s->ws->keys[bucket] == child;
    if (!shared && child && (s->defs == INV_DEFS || depth == INV_DEPTH)) {
        s->budget = 1;
        return depth;
    }
    if (!inventory_entry(s) || !inventory_room(s, s->references)) return depth;
    BenderTable *edge = inventory_table(s, 16);
    if (!edge) return depth;
    inventory_int(edge, "from", frame->id);
    inventory_int(edge, "index", index);
    inventory_kw(edge, "reference", "invalid");
    int32_t id = shared ? s->ws->ids[bucket] : s->defs;
    if (shared) {
        inventory_int(edge, "to", id);
        inventory_kw(edge, "reference", s->ws->active[id] ? "cycle" : "shared");
    } else if (child) {
        inventory_kw(edge, "reference", "unreported");
    }
    bender_array_push(s->references, bender_wrap_table(edge));
    s->edges++;
    s->entries++;
    if (!valid) s->invalid = 1;
    if (!child || shared) return depth;
    depth++;
    s->ws->stack[depth] = (InventoryFrame){child, id, 0, index};
    inventory_unit(s, child, depth, valid);
    /* A unit may fail entry/byte/work admission before publishing a summary.
     * Keep an explicit unreported edge, never a dangling canonical target. */
    if (s->functions->count == id) return depth - 1;
    inventory_insert(s, bucket, child, id);
    s->ws->active[id] = 1;
    inventory_int(edge, "to", id);
    inventory_kw(edge, "reference", "first");
#ifdef BENDER_INVENTORY_TEST_GC
    /* Only valid graph fixtures enable this matching-amalgamation hook. */
    if (bender_inventory_test_gc) bender_collect();
#endif
    return depth;
}

static void inventory_walk(Inventory *s, const BenderFuncDef *first, int recurse) {
    if (!first) { s->invalid = 1; return; }
    inventory_insert(s, 0, first, 0);
    s->ws->stack[0].def = first;
    s->ws->active[0] = 1;
    int32_t depth = 0;
    inventory_unit(s, first, 0, inventory_preflight(first));
    while (!s->budget && depth >= 0) {
        InventoryFrame *frame = s->ws->stack + depth;
        if (!inventory_work(s, 1)) break;
        if (!recurse || !inventory_preflight(frame->def) || frame->next == frame->def->defs_length) {
            s->ws->active[frame->id] = 0;
            depth--;
        } else {
            depth = inventory_child(s, depth);
        }
    }
}

/* Internal private diagnostic entry, not public C ABI. GC cannot run inside
 * primitive allocation helpers; shadow roots protect explicit safe test GCs.
 * No callbacks, optimizer, native validation/attachment or user hashing. */
Bender bender_bytecode_inventory(BenderFunction *function, int recurse) {
    Inventory s;
    memset(&s, 0, sizeof(s));
    s.bytes = INV_RESERVE + sizeof(Inventory);
    size_t mark = bender_gcshadow_mark();
    bender_gcshadow_push(bender_wrap_function(function));
    /* Fixed terminal reserve covers all these maps/arrays and literal keys;
     * no terminal allocation is required after a budget failure. */
    BenderTable *root = bender_table(31);
    bender_gcshadow_push(bender_wrap_table(root));
    BenderTable *totals = bender_table(31);
    BenderTable *limits = bender_table(31);
    s.functions = bender_array(0);
    s.references = bender_array(0);
    inventory_put(root, "functions", bender_wrap_array(s.functions));
    inventory_put(root, "edges", bender_wrap_array(s.references));
    inventory_put(root, "totals", bender_wrap_table(totals));
    inventory_put(root, "limits", bender_wrap_table(limits));
    inventory_limits(limits);
    inventory_int(root, "version", 1);
    inventory_kw(root, "mode", "report-only");
    inventory_kw(root, "analysis-level", "inventory");
    inventory_kw(root, "escape-analysis", "not-performed");
    inventory_bool(root, "recurse", recurse);
    inventory_kw(root, "validation-scope", "partial-structural-checks");
    inventory_kw(root, "word-count-scope", "admitted-word-ranges");
    if (inventory_charge(&s, 1, sizeof(InventoryWorkspace))) {
        s.ws = bender_malloc(sizeof(InventoryWorkspace));
        if (!s.ws) { BENDER_OUT_OF_MEMORY; }
        memset(s.ws, 0, sizeof(InventoryWorkspace));
        inventory_walk(&s, function->def, recurse);
        bender_free(s.ws);
    }
    inventory_bool(root, "complete", !s.budget && !s.invalid);
    inventory_kw(root, "status", s.budget ? "partial" : s.invalid ? "invalid" : "ok");
    inventory_kw(root, "reason", s.budget ? "budget-exceeded" : s.invalid ? "validation-failed" : "none");
    inventory_bool(totals, "complete", !s.budget && !s.invalid);
    inventory_bool(totals, "counts-observed", 1);
    inventory_int(totals, "functions", s.functions->count);
    inventory_int(totals, "sites", s.sites);
    inventory_int(totals, "edges", s.edges);
    inventory_int(totals, "scanned-words", s.words);
    inventory_int(totals, "symbolmap-entries", s.maps);
    inventory_int(totals, "accounted-bytes", (int32_t)s.bytes);
    inventory_int(totals, "reported-entries", s.entries);
    inventory_int(totals, "work-units", s.work);
    bender_gcshadow_pop_to(mark);
    return bender_wrap_table(root);
}

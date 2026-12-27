/* AI-authored independent mark-completeness walk. Included by gc_nursery.c.
 * No production marking helper is called here. Paths are queue-parent links. */
#if BENDER_NURSERY_COUNT
typedef struct {
    void *ptr;
    int kind, shallow;
    size_t parent;
    const char *label;
} BNNode;
typedef struct {
    BNState *state;
    BNNode *nodes;
    size_t count, cap, current;
    size_t *slots, sc;
    int errors, scope;
    uint32_t owner;
#if BENDER_NURSERY_PAGES
    uint32_t stack_owner; /* Nonzero only while enumerating owned stack values. */
#endif
#line 17 "src/core/gc_nursery_walk.c"
} BNWalk;
enum { BN_DEF = 32, BN_ENV };
static size_t bn_hash(void *p, int kind) {
    uintptr_t x = (uintptr_t)p;
    x ^= x >> 17; x *= (uintptr_t)0xed5ad4bbU; x ^= x >> 11;
    return (size_t)(x ^ (unsigned)kind);
}
static void bn_error(BNWalk *w, const char *why, BNNode *n) {
    if (w->errors++ < 16) {
        /* Labels are bounded by the walk's fixed edge vocabulary. */
        char path[4096]; size_t used = 0, index = (size_t)(n - w->nodes);
        path[0] = 0;
        for (unsigned i = 0; index != SIZE_MAX && i < 24; i++) {
            int k = snprintf(path + used, sizeof(path) - used, "%s%s", i ? " <- " : "", w->nodes[index].label);
            if (k < 0 || (size_t)k >= sizeof(path) - used) break;
            used += (size_t)k; index = w->nodes[index].parent;
        }
        if (index != SIZE_MAX) snprintf(path + used, sizeof(path) - used, " <- ...");
        bender_gc_diag_printf("nursery oracle: %s type=%d object=%p path=%s\n", why, n->kind, n->ptr, path);
    }
}
#if BENDER_NURSERY_PAGES
/* AI-authored B2a edge hook: before target deduplication, including upgrades.
 * Only direct ordinary object fields carry physical-source provenance. */
static BenderGCObject *bn_head(void *p, int kind) {
    switch (kind) {
        case BENDER_STRING: return (BenderGCObject *)bender_string_head(p);
        case BENDER_TUPLE: return (BenderGCObject *)bender_tuple_head(p);
        case BENDER_STRUCT: return (BenderGCObject *)bender_struct_head(p);
        case BENDER_ABSTRACT: return bender_abstract_gcobject(p);
        default: return p;
    }
}
static void bn_summary_edge(BNWalk *w, void *p, int kind) {
    BenderSlabState *ss = bender_vm.slab_state;
    if (!ss || w->scope || bender_vm.gc_minor_phase || !p) return;
    BenderSlabPage *target = bender_slab_page_for(bn_head(p, kind));
    if (!target || !bender_np_lookup(&ss->nursery_pages, target)) return;
    BenderSlabPage *source = NULL;
    if (w->current != SIZE_MAX) {
        BNNode *n = w->nodes + w->current;
        switch (n->kind) {
            case BENDER_ARRAY: case BENDER_TABLE: case BENDER_STRUCT:
            case BENDER_TUPLE: case BENDER_FUNCTION: case BN_DEF:
                source = bender_slab_page_for(bn_head(n->ptr, n->kind)); break;
            default: break;
        }
    }
    if (w->current != SIZE_MAX && w->nodes[w->current].ptr == bender_vm.proc_registry)
        source = NULL; /* Registry provenance is deliberately UNKNOWN in B2a. */
    if (w->stack_owner) {
        bender_np_summary_owner_edge(&ss->nursery_pages, target,
            (uint64_t)(uintptr_t)ss, w->stack_owner);
        return;
    }
    uint32_t owner = source && !source->mixed ? source->owner : 0;
#line 68 "src/core/gc_nursery_walk.c"
    /* This address identity is collection-local, never valid across VM lifetimes. */
    bender_np_summary_edge(&ss->nursery_pages, target,
        (uint64_t)(uintptr_t)ss, owner, source, owner != 0);
}
#endif
static void bn_add(BNWalk *w, void *p, int kind, int shallow, const char *label) {
#if BENDER_NURSERY_PAGES
    bn_summary_edge(w, p, kind);
#endif
    if (!p || w->state->stats.incomplete) return;
    if (!w->sc || (w->count + 1) > w->sc / 2) {
        if (!bn_grow(w->state, (void **)&w->slots, &w->sc, sizeof(size_t))) return;
        memset(w->slots, 0, w->sc * sizeof(size_t));
        for (size_t i = 0; i < w->count; i++) {
            size_t h = bn_hash(w->nodes[i].ptr, w->nodes[i].kind) & (w->sc - 1);
            while (w->slots[h]) h = (h + 1) & (w->sc - 1);
            w->slots[h] = i + 1;
        }
    }
    size_t h = bn_hash(p, kind) & (w->sc - 1);
    while (w->slots[h]) {
        BNNode *n = &w->nodes[w->slots[h] - 1];
        if (n->ptr == p && n->kind == kind) {
            if (!shallow && n->shallow) {
                /* Queue an upgrade even if the shallow node was processed. */
                n->shallow = 0;
                break;
            }
            return;
        }
        h = (h + 1) & (w->sc - 1);
    }
    if (w->count == w->cap &&
        !bn_grow(w->state, (void **)&w->nodes, &w->cap, sizeof(BNNode))) return;
    w->nodes[w->count] = (BNNode){p, kind, shallow, w->current, label};
    w->slots[h] = ++w->count;
}
static void bn_value(BNWalk *w, Bender x, const char *label) {
    int t = bender_type(x);
    switch (t) {
        case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD:
            bn_add(w, (void *)bender_unwrap_string(x), BENDER_STRING, 0, label); break;
        case BENDER_ARRAY: case BENDER_TABLE: case BENDER_STRUCT:
        case BENDER_TUPLE: case BENDER_BUFFER: case BENDER_FUNCTION:
        case BENDER_ABSTRACT: case BENDER_FIBER:
            bn_add(w, bender_unwrap_pointer(x), t, 0, label); break;
        default: break;
    }
}
static void bn_values(BNWalk *w, const Bender *v, int32_t n, const char *label) {
    if (v) for (int32_t i = 0; i < n; i++) bn_value(w, v[i], label);
}
static void bn_emit(const BenderNurseryEdge *e, void *ctx) {
    BNWalk *w = ctx;
    if (e->kind == BN_VALUE) bn_value(w, e->value, "callback value");
    else bn_add(w, e->raw, e->kind == BN_FUNCDEF ? BN_DEF : BENDER_FIBER,
                e->kind == BN_SHALLOW, "callback raw");
}
static void bn_callback(BNWalk *w, void *p, int kind) {
    int found = bender_nursery_replay(p, kind, bn_emit, w);
    if (found != 1) bn_error(w, found ? "indeterminate dispatch" : "missing dispatch", &w->nodes[w->current]);
}
static void bn_compiler(BNWalk *w, BenderCompiler *c) {
    bn_add(w, c->env, BENDER_TABLE, 0, "compiler env");
    bn_add(w, c->lints, BENDER_ARRAY, 0, "compiler lints");
    bn_add(w, c->result.funcdef, BN_DEF, 0, "compiler result");
    for (int32_t i = 0; i < bender_v_count(c->ssa_defs); i++)
        bn_add(w, c->ssa_defs[i], BN_DEF, 0, "semantic SSA child");
    for (int32_t i = 0; i < bender_v_count(c->numeric_hints); i++) {
        bn_value(w, c->numeric_hints[i].hint, "numeric hint");
        bn_add(w, c->numeric_hints[i].child, BN_DEF, 0, "numeric child");
    }
    for (int32_t i = 0; i < bender_v_count(c->retained_defs); i++) {
        bn_value(w, c->retained_defs[i].hint, "retained hint");
        bn_add(w, c->retained_defs[i].parent, BN_DEF, 0, "retained parent");
        bn_add(w, c->retained_defs[i].child, BN_DEF, 0, "retained child");
    }
    for (BenderScope *s = c->scope; s; s = s->parent) {
        bn_values(w, s->consts, bender_v_count(s->consts), "scope constant");
        for (int32_t i = 0; i < bender_v_count(s->syms); i++) {
            bn_value(w, s->syms[i].slot.constant, "scope symbol constant");
            bn_add(w, (void *)s->syms[i].sym, BENDER_STRING, 0, "scope symbol");
            bn_add(w, (void *)s->syms[i].sym2, BENDER_STRING, 0, "scope secondary symbol");
        }
        for (int32_t i = 0; i < bender_v_count(s->defs); i++)
            bn_add(w, s->defs[i], BN_DEF, 0, "scope def");
    }
}
/* Private scheduler inventories are enumerated in their owning modules, not
 * through the production mark functions or observations of calls to them. */
static void bn_root_emit(const BenderNurseryEdge *e, void *ctx) { bn_emit(e, ctx); }
static void bn_bucket(BNWalk *w, BenderSlabState *ss, uint32_t owner) {
    if (!ss || !ss->xfb_buckets) return;
    struct BenderXfbBucketNode *n = ss->xfb_buckets[owner % BENDER_XFB_NBUCKETS];
    for (; n; n = n->next) if (n->owner == owner) {
        bn_values(w, n->data, (int32_t)n->count, "owner remembered"); break;
    }
}
static void bn_roots(BNWalk *w, BenderFiber *target, int scope) {
    BNState *s = w->state;
    int full = !scope || BENDER_GC_SCOPED_FULL == bender_gc_scoped_mode();
    BenderSlabState *ss = bender_vm.slab_state;
    bn_add(w, bender_vm.top_dyns, BENDER_TABLE, 0, "VM dynamic");
    bn_add(w, bender_vm.profile_table, BENDER_TABLE, 0, "VM profile");
    bn_add(w, bender_vm.proc_registry, BENDER_TABLE, 0, "VM process registry");
    if (full || scope == 2) {
        for (size_t i = 0; i < s->root_count; i++) bn_value(w, bender_vm.roots[i], "C root");
        for (size_t i = 0; i < bender_vm.shadow_count; i++) bn_value(w, bender_vm.shadow_roots[i], "shadow root");
        for (BenderCompiler *c = bender_vm.compiler_stack; c; c = c->compiler_next) bn_compiler(w, c);
#ifdef BENDER_EV
        bender_nursery_proc_roots(bn_root_emit, w, full, 1, 0);
#endif
    }
    if (full) {
        bn_add(w, bender_vm.root_fiber, BENDER_FIBER, 0, "VM root fiber");
        if (ss) for (size_t i = 0; i < ss->xfb_count; i++) bn_value(w, ss->xfb[i], "global remembered");
#ifdef BENDER_EV
        bender_nursery_ev_roots(bn_root_emit, w, 0);
#endif
    }
    if (scope) {
        bn_add(w, target, BENDER_FIBER, 0, "scope target");
        bn_bucket(w, ss, target->gc_owner);
        if (scope == 1) {
            bn_add(w, bender_vm.native_leaf_originals, BENDER_TABLE, 0, "native originals");
#ifdef BENDER_EV
            bender_nursery_proc_roots(bn_root_emit, w, 0, 0, 1);
            if (!full) bender_nursery_ev_roots(bn_root_emit, w, 1);
#endif
        } else {
            BenderProcess *p = target->proc;
            bn_add(w, target->env, BENDER_TABLE, 0, "process env");
            bn_add(w, p->mbox, BENDER_ABSTRACT, 0, "process mailbox");
            bn_add(w, p->sup, BENDER_ABSTRACT, 0, "process supervisor");
            bn_add(w, p->stash, BENDER_ARRAY, 0, "process stash");
            bn_add(w, p->monitors, BENDER_ARRAY, 0, "process monitors");
            bn_value(w, p->exit_reason, "process exit");
#ifdef BENDER_EV
            bender_nursery_proc_mailbox(p, bn_root_emit, w);
#endif
        }
    }
}
#if BENDER_NURSERY_PAGES
/* AI-authored B2b: only arguments and frame value slots carry fiber ownership.
 * Match the private nursery routing identity, not the fiber object's slab. */
static void bn_stack_values(BNWalk *w, BenderFiber *f, const Bender *v,
                            int32_t n, const char *label) {
    w->stack_owner = f != bender_vm.root_fiber && !f->heap_strict &&
        f->gc_total_bytes >= BENDER_SLAB_PAGE_SIZE ? f->gc_owner : 0;
#ifdef BENDER_NP_TEST_STACK_UNKNOWN_NONE
    if (!w->stack_owner) w->stack_owner = f->gc_owner;
#endif
    bn_values(w, v, n, label);
    w->stack_owner = 0;
}
#else
#define bn_stack_values(w, f, v, n, label) bn_values(w, v, n, label)
#endif
#line 209 "src/core/gc_nursery_walk.c"
static void bn_fiber(BNWalk *w, BenderFiber *f) {
#ifdef BENDER_NP_TEST_FIBER_INTERNAL_OWNER
    w->stack_owner = f->gc_owner;
#endif
#line 210 "src/core/gc_nursery_walk.c"
    bn_add(w, f->proc, BENDER_ABSTRACT, 0, "fiber process");
    bn_value(w, f->last_value, "fiber last"); bn_value(w, f->in_value, "fiber input");
    bn_value(w, f->out_payload, "fiber output");
#ifdef BENDER_EV
    bn_value(w, f->interrupt_value, "fiber interrupt");
#endif
    bn_add(w, f->resume_fiber, BENDER_FIBER, 0, "fiber resumer");
    BenderFiberStatus status = bender_fiber_status(f);
    if (status != BENDER_STATUS_DEAD && status != BENDER_STATUS_ERROR) {
        bn_stack_values(w, f, f->data + f->stackstart, f->stacktop - f->stackstart, "fiber arguments");
        int32_t top = f->stackstart - BENDER_FRAME_SIZE;
        for (int32_t i = f->frame; i > 0;) {
            BenderStackFrame *frame = (BenderStackFrame *)(f->data + i - BENDER_FRAME_SIZE);
            bn_add(w, frame->func, BENDER_FUNCTION, 0, "frame function");
            bn_add(w, frame->env, BN_ENV, 0, "frame environment");
            bn_stack_values(w, f, f->data + i, top - i, "fiber stack");
            top = i - BENDER_FRAME_SIZE; i = frame->prevframe;
        }
    }
    bn_add(w, f->env, BENDER_TABLE, 0, "fiber env");
    bn_add(w, f->child, BENDER_FIBER, 0, "fiber child");
#ifdef BENDER_EV
    bn_add(w, f->supervisor_channel, BENDER_ABSTRACT, 0, "fiber supervisor");
    bn_add(w, f->ev_stream, BENDER_ABSTRACT, 0, "fiber stream");
    bender_nursery_ev_edges(f, bn_root_emit, w);
    if (f->ev_callback) bn_callback(w, f, 1);
#endif
}
static void bn_record_ref(void *ctx, Bender v) { bn_value((BNWalk *) ctx, v, "record field"); }
static void bn_visit(BNWalk *w, BNNode n) {
    BenderGCObject *head = n.ptr;
    switch (n.kind) {
        case BENDER_STRING: head = (BenderGCObject *)bender_string_head(n.ptr); break;
        case BENDER_TUPLE: head = (BenderGCObject *)bender_tuple_head(n.ptr); break;
        case BENDER_STRUCT: head = (BenderGCObject *)bender_struct_head(n.ptr); break;
        case BENDER_ABSTRACT: head = bender_abstract_gcobject(n.ptr); break;
    }
#ifdef BENDER_EV
    if (n.kind == BENDER_ABSTRACT && bender_gc_type(head) == BENDER_MEMORY_THREADED_ABSTRACT) {
        Bender marker = bender_table_get(&bender_vm.threaded_abstracts, bender_wrap_abstract(n.ptr));
        if (!bender_checktype(marker, BENDER_NUMBER) || bender_unwrap_number(marker) != (double)bender_vm.gc_visit_cycle)
            bn_error(w, "unvisited threaded abstract", &w->nodes[w->current]);
    } else
#endif
    if (!bender_gc_reachable(head) && !(head->flags & BENDER_MEM_DISABLED) &&
        ((!bender_vm.gc_minor_phase && !w->owner) ||
         (bender_slab_page_sweepable(bender_slab_page_for(head), bender_vm.gc_minor_phase, w->owner) &&
          !(bender_vm.gc_minor_phase && n.kind == BENDER_FIBER))))
        bn_error(w, "unmarked", &w->nodes[w->current]);
    /* Threaded abstracts use visit cycles, never the stamp ledger. */
    if (bender_gc_type(head) != BENDER_MEMORY_THREADED_ABSTRACT) {
        int eligible = !(head->flags & BENDER_MEM_DISABLED) &&
            ((!bender_vm.gc_minor_phase && !w->owner) ||
             (bender_slab_page_sweepable(bender_slab_page_for(head), bender_vm.gc_minor_phase, w->owner) &&
              !(bender_vm.gc_minor_phase && n.kind == BENDER_FIBER)));
        BNMark *m = bn_mark_find(w->state, head);
        if (m) m->seen = 1;
        if ((eligible || m) && (!m || m->collection != w->state->collection || m->count != 1 || !bender_gc_reachable(head)))
            bn_error(w, "ledger first-stamp mismatch", &w->nodes[w->current]);
    }
    if (n.shallow) { w->state->stats.shallow_holders++; return; }
    switch (n.kind) {
        case BENDER_ARRAY: {
            BenderArray *a = n.ptr;
            if (bender_gc_type(head) == BENDER_MEMORY_ARRAY) bn_values(w, a->data, a->count, "array element");
            break;
        }
        case BENDER_TABLE: {
            BenderTable *t = n.ptr;
            int type = bender_gc_type(head);
            for (int32_t i = 0; i < t->capacity; i++) {
                if (type == BENDER_MEMORY_TABLE || type == BENDER_MEMORY_TABLE_WEAKV) bn_value(w, t->data[i].key, "table key");
                if (type == BENDER_MEMORY_TABLE || type == BENDER_MEMORY_TABLE_WEAKK) bn_value(w, t->data[i].value, "table value");
            }
            bn_add(w, t->proto, BENDER_TABLE, 0, "table prototype"); break;
        }
        case BENDER_STRUCT: {
            const BenderKV *kv = n.ptr;
            for (int32_t i = 0; i < bender_struct_capacity(kv); i++) {
                bn_value(w, kv[i].key, "struct key"); bn_value(w, kv[i].value, "struct value");
            }
            bn_add(w, (void *)bender_struct_proto(kv), BENDER_STRUCT, 0, "struct prototype"); break;
        }
        case BENDER_TUPLE: bn_values(w, n.ptr, bender_tuple_length((Bender *)n.ptr), "tuple element"); break;
        case BENDER_FUNCTION: {
            BenderFunction *f = n.ptr;
            bn_add(w, f->def, BN_DEF, 0, "function def");
            if (f->def) for (int32_t i = 0; i < f->def->environments_length; i++) bn_add(w, f->envs[i], BN_ENV, 0, "closure environment");
            break;
        }
        case BN_ENV: {
            BenderFuncEnv *e = n.ptr;
            if (e->offset > 0) bn_add(w, e->as.fiber, BENDER_FIBER, 0, "environment owner");
            else bn_values(w, e->as.values, e->length, "environment value");
            break;
        }
        case BN_DEF: {
            BenderFuncDef *d = n.ptr;
            bn_values(w, d->constants, d->constants_length, "funcdef constant");
            for (int32_t i = 0; i < d->defs_length; i++) bn_add(w, d->defs[i], BN_DEF, 0, "nested def");
            bn_add(w, (void *)d->source, BENDER_STRING, 0, "def source");
            bn_add(w, (void *)d->name, BENDER_STRING, 0, "def name");
            if (d->symbolmap) for (int32_t i = 0; i < d->symbolmap_length; i++) bn_add(w, (void *)d->symbolmap[i].symbol, BENDER_STRING, 0, "def symbol");
            break;
        }
        case BENDER_FIBER: bn_fiber(w, n.ptr); break;
        case BENDER_ABSTRACT: {
            if (bender_abstract_is_record(n.ptr)) {
                /* AI-authored: record fields, read from the descriptor. */
                bender_record_each_ref(n.ptr, bn_record_ref, w);
                break;
            }
            const BenderAbstractType *at = bender_abstract_type(n.ptr);
            if (!at) bn_error(w, "destructive abstract mutation", &w->nodes[w->current]);
            else if (at->gcmark) bn_callback(w, n.ptr, 0);
            break;
        }
    }
}
#include "gc_nursery_census.c"
void bender_nursery_verify(BenderFiber *target, int scope) {
    BNState *s = bender_vm.nursery_record;
    if (!s) return;
    if (!BN_FULL_TRACING_ACTIVE()) {
        bender_gc_diag_printf("nursery oracle: INDETERMINATE (narrow mode retains pruning)\n");
        return;
    }
    if (s->current != SIZE_MAX || bender_vm.root_count != s->root_count) abort();
    BNWalk w = {0}; w.state = s; w.current = SIZE_MAX;
    w.scope = scope; w.owner = scope ? target->gc_owner : 0;
#if BENDER_NURSERY_PAGES
    BenderNurseryPages *summary = bender_vm.slab_state ? &((BenderSlabState *)bender_vm.slab_state)->nursery_pages : NULL;
    if (summary && !scope && !bender_vm.gc_minor_phase)
        bender_np_summary_begin(summary, s->collection);
#endif
    bn_roots(&w, target, scope);
    for (size_t i = 0; i < w.count && !s->stats.incomplete; i++) {
        w.current = i; BNNode n = w.nodes[i]; bn_visit(&w, n);
    }
    for (size_t i = 0; i < s->mc; i++) if (s->marks[i].head &&
        (!s->marks[i].seen || s->marks[i].collection != s->collection || s->marks[i].count != 1)) {
        bender_gc_diag_printf("nursery oracle: ledger unexpected first-stamp object=%p\n", s->marks[i].head);
        w.errors++;
    }
    bn_census(&w);
    if (w.errors || s->stats.incomplete) {
        bender_gc_diag_printf("nursery oracle: FAIL errors=%d incomplete=%d\n", w.errors, s->stats.incomplete); abort();
    }
#if BENDER_NURSERY_PAGES
    if (summary && !scope && !bender_vm.gc_minor_phase)
        summary->summary_valid = !w.errors && !s->stats.incomplete;
#endif
    BN_TICKET_CLEAN(s); bender_free(w.nodes); bender_free(w.slots);
}
#endif

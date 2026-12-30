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


/* AI-authored module split: marking. bender_mark with its recursion budget,
 * the per-type markers (string, buffer, abstract, array, table, struct,
 * tuple), the bunch markers, the iterative closure-environment work list and
 * its drain, funcdef and function marking, compiler root marking, the fiber
 * marker, and the shallow fiber mark. Moved verbatim from src/core/gc.c
 * (behavior-preserving refactor); see docs/internals/gc-module-map.md. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "symcache.h"
#include "gc.h"
#include "gc_internal.h"
#include "proc.h"
#include "util.h"
#include "fiber.h"
#include "ev.h"
#include "vector.h"
#include "compile.h"
#include "arena.h"
#include "record.h"
#endif

/* ------------------------------------------------------------------------
 * Iterative closure-environment marking.
 *
 * Marking used to recurse one C frame per object edge:
 *   bender_mark -> mark_function -> mark_funcenv -> mark_many -> bender_mark
 * so a deep chain of closures (a lazy sequence, a recursive builder, deeply
 * nested generated code) exhausted the C stack inside a collection and
 * crashed on the guard page instead of raising an error. Measured onset was
 * ~150k-180k links.
 *
 * Only the closure-environment edge needs to be iterative to remove that
 * unbounded recursion: every other container marker (tuple, array, table,
 * struct, buffer) recurses through a fixed number of frames and its children
 * are bounded by the container's own size, whereas an environment chain is
 * unbounded by construction. Enqueuing environments here makes mark depth
 * constant for the one edge that grows without limit.
 *
 * The queue is thread-local and saved/restored around each drain: marking can
 * re-enter (bender_env_maybe_detach allocates, which may itself collect), so an
 * inner operation must not observe or clobber the outer operation's pending
 * work. It grows with raw realloc for the same reason bender_gcroot does -- a
 * push must never be able to trigger the collection it is protecting against.
 * ---------------------------------------------------------------------- */
BENDERGC_TLS_DEF(BenderFuncEnv **, env_queue, NULL);
BENDERGC_TLS_DEF(size_t, env_queue_count, 0);
BENDERGC_TLS_DEF(size_t, env_queue_capacity, 0);
BENDERGC_TLS_DEF(int, env_queue_draining, 0);

/* debug/gc-env-queue-stats: work-list reallocs and absorbs of
 * bender_drain_env_queue on this thread. */
BENDER_THREAD_LOCAL uint64_t bender_env_queue_grows = 0;
BENDER_THREAD_LOCAL uint64_t bender_env_queue_absorbs = 0;

BENDERGC_PRIVATE void bender_env_queue_push(BenderFuncEnv *env) {
    size_t newcount = env_queue_count + 1;
    if (newcount > env_queue_capacity) {
        size_t newcap = env_queue_capacity ? env_queue_capacity * 2 : 64;
        if (newcap < newcount) newcap = newcount;
        env_queue = bender_realloc(env_queue, sizeof(BenderFuncEnv *) * newcap);
        if (NULL == env_queue) BENDER_OUT_OF_MEMORY;
        env_queue_capacity = newcap;
    }
    env_queue[env_queue_count] = env;
    env_queue_count = newcount;
}

#ifdef BENDER_EV
/* Phase 2b-iii + Erlang-parity residual O(n) fix: a minor's mark phase
 * can flip a threaded abstract's registry "visited this cycle" marker
 * (gc.c first-visit gcmark dispatch), but bender_collect_minor calls
 * bender_sweep_heaps directly, never bender_sweep -- so with the original
 * boolean marker only a full bender_sweep's reset loop ever cleared it,
 * and a stale true marker would let the next cycle's mark skip re-running
 * gcmark on that abstract's internals (exactly the Phase 1
 * bender_mark_table crash chain pointed at via bender_thread_handle_mark).
 *
 * ORIGINAL FIX (O(n) per minor): a post-minor pass reset every abstract
 * entry back to false -- but it walked the ENTIRE registry table
 * (capacity-sized, ~= every channel/abstract ever registered) after
 * EVERY fiber minor. With minors ~= N actors and registry ~= N entries
 * that is O(N^2) overall, and it measured as 97% of all samples in a
 * `sample` profile of bench/agents.ben N=100000 (see
 * docs/internals/proc-lanes.md).
 *
 * CURRENT FORM (O(1) per collection): the marker is a per-collection
 * CYCLE STAMP (BenderVM.gc_visit_cycle, bumped in bender_gc_epoch_next
 * at the start of every collection). An entry is "visited this
 * collection" iff its registry value is a number equal to the current
 * cycle. Stamps from previous cycles are automatically stale -- no
 * reset pass at all. The marker never touches the refcount,
 * home_gc_authorized, or any teardown decision, which stay major-only
 * (a minor still cannot decide liveness/teardown).
 *
 * Valid registry values: nil (never registered), false (registered,
 * not visited -- written by abstract.c's registration and re-arm
 * paths, marsh.c's transfer, bender_sweep's post-major reset, and
 * tombstones), or a number (the cycle that last visited it; stale
 * numbers read as not-visited). uint32 wrap needs the same entry to
 * survive, unvisited, exactly 2^32 collections -- accounting noise
 * only, same class as gc_owner wrap. */
BENDERGC_PRIVATE int bender_threaded_visited(Bender marker) {
    return bender_checktype(marker, BENDER_NUMBER)
           && bender_unwrap_number(marker) == (double) bender_vm.gc_visit_cycle;
}
#endif

/* Mark a value */
/* Mark a value */
BENDER_HOT void bender_mark(Bender x) { BN_EDGE(BN_VALUE, x, NULL);
    if (depth) {
        depth--;
        switch (bender_type(x)) {
            default:
                break;
            case BENDER_STRING:
            case BENDER_KEYWORD:
            case BENDER_SYMBOL:
                bender_mark_string(bender_unwrap_string(x));
                break;
            case BENDER_FUNCTION:
                bender_mark_function(bender_unwrap_function(x));
                break;
            case BENDER_ARRAY:
                bender_mark_array(bender_unwrap_array(x));
                break;
            case BENDER_TABLE:
                bender_mark_table(bender_unwrap_table(x));
                break;
            case BENDER_STRUCT:
                bender_mark_struct(bender_unwrap_struct(x));
                break;
            case BENDER_TUPLE:
                bender_mark_tuple(bender_unwrap_tuple(x));
                break;
            case BENDER_BUFFER:
                bender_mark_buffer(bender_unwrap_buffer(x));
                break;
            case BENDER_FIBER:
                bender_mark_fiber(bender_unwrap_fiber(x));
                break;
            case BENDER_ABSTRACT:
                bender_mark_abstract(bender_unwrap_abstract(x));
                break;
        }
        depth++;
    } else {
        bender_gcroot(x);
    }
}

BENDERGC_PRIVATE void bender_mark_string(const uint8_t *str) {
    /* AI-authored (G1 Step 5.4): the OLD stop runs once per object, after
     * the already-marked test, as in every marker. */
    if (bender_gc_reachable(bender_string_head(str))) return;
    BENDER_GEN_OLD_STOP(bender_string_head(str));
    bender_gc_mark(bender_string_head(str));
}

BENDERGC_PRIVATE void bender_mark_buffer(BenderBuffer *buffer) {
    if (bender_gc_reachable(buffer)) return;
    BENDER_GEN_OLD_STOP(buffer);
    bender_gc_mark(buffer);
}

BENDERGC_PRIVATE void bender_mark_abstract(void *adata) {
#ifdef BENDER_ASAN_UAF_TRACE
    if ((uintptr_t) adata < 4096) {
        char bbuf[128];
        int bl = snprintf(bbuf, sizeof bbuf,
                "[bogus-abstract] adata=%p ra=%p\n", adata,
                BENDER_GC_CALLER_ADDRESS());
        if (bl > 0 && (size_t) bl < sizeof bbuf)
            bender_gc_diag_write(2, bbuf, (unsigned int) bl);
        abort();
    }
    if (NULL == bender_abstract_type(adata)) {
        char bbuf[512];
        int bl = snprintf(bbuf, sizeof bbuf,
#ifdef BENDER_WINDOWS
                "[mark-tombstoned] adata=%p ra0=%p\n", adata,
                BENDER_GC_CALLER_ADDRESS());
#else
                "[mark-tombstoned] adata=%p"
                " ra0=%p ra1=%p ra2=%p ra3=%p ra4=%p ra5=%p ra6=%p\n", adata,
                BENDER_GC_CALLER_ADDRESS(),
                __builtin_return_address(1),
                __builtin_return_address(2),
                __builtin_return_address(3),
                __builtin_return_address(4),
                __builtin_return_address(5),
                __builtin_return_address(6));
#endif
        if (bl > 0 && (size_t) bl < sizeof bbuf)
            bender_gc_diag_write(2, bbuf, (unsigned int) bl);
        abort();
    }
#endif
    /* AI-authored: GC records (bare header, pointer map; gc_record.c). */
    if (bender_abstract_is_record(adata)) {
        bender_mark_record(adata);
        return;
    }
#ifdef BENDER_EV
    /* Check if abstract type is a threaded abstract type. If it is, marking means
     * updating the threaded_abstract table. */
    /* Records (bare GC header, no BenderAbstractHead) are never threaded:
     * the header is located record-aware; the head fields read inside
     * this branch exist because the memory type is THREADED_ABSTRACT. */
    if ((bender_abstract_gcobject(adata)->flags & BENDER_MEM_TYPEBITS) == BENDER_MEMORY_THREADED_ABSTRACT) {
        /* A home major mark authorizes teardown deferral; only an
         * unvisited entry at the end of a complete home major revokes it.
         * Foreign, minor, and scoped traversals cannot change the grant.
         * The four-bit GC epoch is not a durable lifetime verdict. */
        if (bender_vm.gc_mark_phase && !bender_vm.gc_minor_phase &&
                bender_abstract_head(adata)->home_vm == (void *) &bender_vm)
            bender_abstract_head(adata)->home_gc_authorized = 1;
        /* Visit-flag semantics: the table's value is this cycle's
         * "already visited" marker -- a per-collection cycle stamp
         * (see bender_threaded_visited); first visit this cycle stamps
         * it and runs gcmark so the abstract's INTERNALS — channel
         * items, pending-entry values — are marked exactly like
         * non-threaded abstracts'. Without this, values buffered
         * inside a channel were collectable at any GC boundary,
         * surviving only while a sender-side reference happened to
         * keep them alive. */
        Bender kv = bender_wrap_abstract(adata);
        Bender registered = bender_table_get(&bender_vm.threaded_abstracts, kv);
        if (!bender_threaded_visited(registered)) {
            /* A foreign raw heap edge can reach this abstract without
             * unmarshaling it first. Its first registry insertion must own
             * a claim, just like a transferred channel-buffer reference.
             * An existing false (or stale-stamp) slot already owns one. */
            if (bender_checktype(registered, BENDER_NIL))
                bender_abstract_incref(adata);
            bender_table_put(&bender_vm.threaded_abstracts, kv,
                            bender_wrap_number((double) bender_vm.gc_visit_cycle));
            /* Stale heap references can outlive the abstract: freed heads
             * are poisoned (type == NULL), nothing left to mark, and
             * reading the freed header is unsound. */
            if (bender_abstract_head(adata)->type && bender_abstract_head(adata)->type->gcmark) {
                BN_PUSH(adata, 0); bender_abstract_head(adata)->type->gcmark(adata, bender_abstract_size(adata)); BN_POP();
            }
        }
        return;
    }
#endif
    BenderGCObject *gco = bender_abstract_gcobject(adata);
    if (bender_gc_reachable(gco))
        return;
    bender_gc_mark(gco);
    const BenderAbstractType *at = bender_abstract_type(adata);
    if (at->gcmark) {
        BN_PUSH(adata, 0); at->gcmark(adata, bender_abstract_size(adata)); BN_POP();
    }
}

/* Mark a bunch of items in memory */
BENDERGC_PRIVATE void bender_mark_many(const Bender *values, int32_t n) {
    if (values == NULL)
        return;
    const Bender *end = values + n;
    while (values < end) {
        bender_mark(*values);
        values += 1;
    }
}

/* Mark a bunch of key values items in memory */
BENDERGC_PRIVATE void bender_mark_keys(const BenderKV *kvs, int32_t n) {
    const BenderKV *end = kvs + n;
    while (kvs < end) {
        bender_mark(kvs->key);
        kvs++;
    }
}

/* Mark a bunch of key values items in memory */
BENDERGC_PRIVATE void bender_mark_values(const BenderKV *kvs, int32_t n) {
    const BenderKV *end = kvs + n;
    while (kvs < end) {
        bender_mark(kvs->value);
        kvs++;
    }
}

/* Mark a bunch of key values items in memory */
BENDERGC_PRIVATE void bender_mark_kvs(const BenderKV *kvs, int32_t n) {
    const BenderKV *end = kvs + n;
    while (kvs < end) {
        bender_mark(kvs->key);
        bender_mark(kvs->value);
        kvs++;
    }
}

BENDERGC_PRIVATE void bender_mark_array(BenderArray *array) {
    if (bender_gc_reachable(array))
        return;
    BENDER_GEN_OLD_STOP(array);
    if (bender_gc_minor_skip((BenderGCObject *) array))
        return;
    bender_gc_mark(array);
    if (bender_gc_type((BenderGCObject *) array) == BENDER_MEMORY_ARRAY) {
        bender_mark_many(array->data, array->count);
    }
}

BENDERGC_PRIVATE void bender_mark_table(BenderTable *table) {
recur: /* Manual tail recursion */
    if (bender_gc_reachable(table))
        return;
    BENDER_GEN_OLD_STOP(table);
    if (bender_gc_minor_skip((BenderGCObject *) table))
        return;
    bender_gc_mark(table);
    enum BenderMemoryType memtype = bender_gc_type(table);
    if (memtype == BENDER_MEMORY_TABLE_WEAKK) {
        bender_mark_values(table->data, table->capacity);
    } else if (memtype == BENDER_MEMORY_TABLE_WEAKV) {
        bender_mark_keys(table->data, table->capacity);
    } else if (memtype == BENDER_MEMORY_TABLE) {
        bender_mark_kvs(table->data, table->capacity);
    }
    /* do nothing for BENDER_MEMORY_TABLE_WEAKKV */
    if (table->proto) {
        table = table->proto;
        goto recur;
    }
}

BENDERGC_PRIVATE void bender_mark_struct(const BenderKV *st) {
recur:
    if (bender_gc_reachable(bender_struct_head(st)))
        return;
    BENDER_GEN_OLD_STOP(bender_struct_head(st));
    bender_gc_mark(bender_struct_head(st));
    bender_mark_kvs(st, bender_struct_capacity(st));
    st = bender_struct_proto(st);
    if (st) goto recur;
}

BENDERGC_PRIVATE void bender_mark_tuple(const Bender *tuple) {
    if (bender_gc_reachable(bender_tuple_head(tuple)))
        return;
    BENDER_GEN_OLD_STOP(bender_tuple_head(tuple));
    bender_gc_mark(bender_tuple_head(tuple));
    bender_mark_many(tuple, bender_tuple_length(tuple));
}

/* Helper to mark function environments */
BENDERGC_PRIVATE void bender_mark_funcenv(BenderFuncEnv *env) {
    if (bender_gc_reachable(env))
        return;
    BENDER_GEN_OLD_STOP(env);
    bender_gc_mark(env);
    /* If closure env references a dead fiber, we can just copy out the stack frame we need so
     * we don't need to keep around the whole dead fiber. */
    bender_env_maybe_detach(env);
    if (env->offset > 0) {
        /* On stack */
        bender_mark_fiber(env->as.fiber);
    } else {
        /* Not on stack */
        bender_mark_many(env->as.values, env->length);
    }
}

/* Drain enqueued closure environments iteratively.
 *
 * The outermost caller owns the drain. Nested calls (a marker reached from
 * inside this loop) only enqueue, so recursion depth stays constant however
 * long the closure chain is. Marking can re-enter -- bender_env_maybe_detach
 * allocates, which may collect -- so the queue is saved and restored around
 * the drain: an inner operation must never consume or discard the outer
 * operation's pending work.
 *
 * env_queue grows with raw realloc, so pushing can never trigger a collection
 * (the same rule bender_gcroot follows). */
BENDERGC_PRIVATE void bender_drain_env_queue(void) {
    BenderFuncEnv **outer_queue;
    size_t outer_count;
    size_t outer_cap;
    if (env_queue_draining) return;
    /* Take ownership of what is queued so far. */
    outer_queue = env_queue;
    outer_count = env_queue_count;
    outer_cap = env_queue_capacity;
    /* Install a fresh private queue for this drain. */
    env_queue = NULL;
    env_queue_count = 0;
    env_queue_capacity = 0;
    env_queue_draining = 1;
    while (outer_count) {
        BenderFuncEnv *env = outer_queue[--outer_count];
        /* Any recursion inside this call enqueues onto the private queue. */
        bender_mark_funcenv(env);
        /* Absorb whatever the private queue accumulated. */
        if (env_queue_count) {
            size_t need = outer_count + env_queue_count;
            bender_env_queue_absorbs++;
            /* Grow geometrically. Regrowing to exactly `need` cost one
             * realloc (and a copy of the whole list) per absorbed env: a
             * single-VM wave's completion minors walk a long env chain,
             * 412.8M reallocs at 100K procs
             * (bench/results/alloc-census-fb62f304). */
            if (need > outer_cap) {
                size_t newcap = outer_cap ? outer_cap * 2 : 64;
                if (newcap < need) newcap = need;
                bender_env_queue_grows++;
                BenderFuncEnv **grown = bender_realloc(outer_queue, sizeof(BenderFuncEnv *) * newcap);
                if (NULL == grown) BENDER_OUT_OF_MEMORY;
                outer_queue = grown;
                outer_cap = newcap;
            }
            memcpy(outer_queue + outer_count, env_queue, sizeof(BenderFuncEnv *) * env_queue_count);
            outer_count += env_queue_count;
            env_queue_count = 0;
        }
    }
    /* Restore the caller's queue state. */
    bender_free(env_queue);
    env_queue = outer_queue;
    env_queue_count = outer_count;
    env_queue_capacity = outer_cap;
    env_queue_draining = 0; BN_ENV_DRAIN();
}

/* GC helper to mark a FuncDef */
BENDERGC_PRIVATE void bender_mark_funcdef(BenderFuncDef *def) {
    int32_t i;
    if (bender_gc_reachable(def))
        return;
    BENDER_GEN_OLD_STOP(def);
    bender_gc_mark(def);
    bender_mark_many(def->constants, def->constants_length);
    for (i = 0; i < def->defs_length; ++i) {
        bender_mark_funcdef(def->defs[i]);
    }
    if (def->source)
        bender_mark_string(def->source);
    if (def->name)
        bender_mark_string(def->name);
    if (def->symbolmap) {
        for (int i = 0; i < def->symbolmap_length; i++) {
            bender_mark_string(def->symbolmap[i].symbol);
        }
    }

}

/* Pin a funcdef held only in C state (the per-lane code cache tables). */
void bender_gc_mark_funcdef_root(BenderFuncDef *def) { BN_EDGE(BN_FUNCDEF, bender_wrap_nil(), def);
    bender_mark_funcdef(def);
}

BENDERGC_PRIVATE void bender_mark_function(BenderFunction *func) {
    int32_t i;
    int32_t numenvs;
    if (bender_gc_reachable(func))
        return;
    BENDER_GEN_OLD_STOP(func);
    bender_gc_mark(func);
    if (NULL != func->def) {
        /* this should always be true, except if function is only partially constructed */
        numenvs = func->def->environments_length;
        for (i = 0; i < numenvs; ++i) {
            bender_env_queue_push(func->envs[i]);
        }
        bender_mark_funcdef(func->def);
        bender_drain_env_queue();
    }
}

/* Phase 2a root discipline: mark everything a live compilation holds in
 * C structs invisible to the collector (scope consts/syms/defs, lint and
 * pin arrays, env, in-progress result). Nested compiles (macros calling
 * compile) chain via compiler_next, most recent first. Scopes form a
 * parent chain from the current (innermost) scope; popped scopes merge
 * their symbols upward and free their vectors, so walking parents covers
 * everything live. Raw symbol bytes are marked by wrapping (symbols are
 * the only string-likes stashed raw); integer/buffer state needs nothing.
 * Runs inside bender_collect, where the compiler stack only ever holds
 * live C-stack state. */
BENDERGC_PRIVATE void bender_mark_compiler(BenderCompiler *c) {
    if (c->env) bender_mark_table(c->env);
    if (c->lints) bender_mark_array(c->lints);
    if (c->result.funcdef) bender_mark_funcdef(c->result.funcdef);
    for (int32_t i = 0; i < bender_v_count(c->ssa_defs); i++) {
        if (c->ssa_defs[i]) bender_mark_funcdef(c->ssa_defs[i]);
    }
    /* AI-authored: candidates may have been pruned by optimization, but
     * their identity must remain live until final-tree membership is checked. */
    for (int32_t i = 0; i < bender_v_count(c->numeric_hints); i++) {
        bender_mark(c->numeric_hints[i].hint);
        bender_mark_funcdef(c->numeric_hints[i].child);
    }
    for (int32_t i = 0; i < bender_v_count(c->retained_defs); i++) {
        bender_mark(c->retained_defs[i].hint);
        if (c->retained_defs[i].parent) bender_mark_funcdef(c->retained_defs[i].parent);
        if (c->retained_defs[i].child) bender_mark_funcdef(c->retained_defs[i].child);
    }
    for (BenderScope *s = c->scope; s; s = s->parent) {
        if (s->consts) {
            bender_mark_many(s->consts, bender_v_count(s->consts));
        }
        if (s->syms) {
            int32_t n = bender_v_count(s->syms);
            for (int32_t i = 0; i < n; i++) {
                bender_mark(s->syms[i].slot.constant);
                if (s->syms[i].sym) {
                    bender_mark(bender_wrap_string(s->syms[i].sym));
                }
                if (s->syms[i].sym2 && s->syms[i].sym2 != s->syms[i].sym) {
                    bender_mark(bender_wrap_string(s->syms[i].sym2));
                }
            }
        }
        if (s->defs) {
            int32_t n = bender_v_count(s->defs);
            for (int32_t i = 0; i < n; i++) {
                if (s->defs[i]) bender_mark_funcdef(s->defs[i]);
            }
        }
    }
}

BENDERGC_PRIVATE void bender_mark_fiber(BenderFiber *fiber) {
    int32_t i, j;
    BenderStackFrame *frame;
recur:
    if (bender_gc_reachable(fiber))
        return;
#ifdef BENDER_ASAN_UAF_TRACE
    if (__asan_address_is_poisoned(fiber)) {
        /* Crash-safe report: direct descriptor write -- bender_eprintf allocates,
         * and a GC inside the GC is how we got here. */
        uint64_t fa = (uint64_t) (uintptr_t) fiber;
        char buf[128];
        char *w = buf;
        const char *pfx = "[uaf-mark] swept fiber 0x";
        for (const char *q = pfx; *q; q++) *w++ = *q;
        for (int shift = 60; shift >= 0; shift -= 4) {
            int nib = (int)((fa >> shift) & 0xF);
            *w++ = nib < 10 ? '0' + nib : 'a' + nib - 10;
        }
        *w++ = '\n';
        while (!bender_gc_diag_write(2, buf, (unsigned int) (w - buf))) {}
        __sanitizer_print_stack_trace();
    }
#endif
    bender_gc_mark(fiber);

    /* P3.5: proc fibers pin their proc (and procs pin their fibers
     * in procat_mark), so neither pointer dangles while the other
     * lives; the cycle collects together. */
    if (NULL != fiber->proc) {
        bender_mark(bender_wrap_abstract(fiber->proc));
    }
#ifdef BENDER_ASAN_UAF_TRACE
    {
        Bender vals[] = {fiber->last_value, fiber->in_value, fiber->out_payload,
#ifdef BENDER_EV
                         fiber->interrupt_value,
#endif
        };
        const char *names[] = {"last", "in", "out",
#ifdef BENDER_EV
                               "interrupt",
#endif
        };
        for (size_t k = 0; k < sizeof(vals) / sizeof(vals[0]); k++) {
            if (bender_checktype(vals[k], BENDER_ABSTRACT)) {
                void *ad = bender_unwrap_abstract(vals[k]);
                if (NULL == bender_abstract_type(ad))
                    fprintf(stderr, "[fiber-stale-field] fiber=%p field=%s adata=%p status=%d\n",
                            (void *) fiber, names[k], ad, (int) bender_fiber_status(fiber));
            }
        }
    }
#endif
    bender_mark(fiber->last_value);
    /* Values in flight across a context switch. The resume argument and
     * the last result live in the fiber struct (not in fiber->data), so
     * they must be marked explicitly or a collection between suspend and
     * resume could free them. The VM clears consumed input when parking
     * or completing, rather than hiding a potentially live root here. */
    bender_mark(fiber->in_value);
    bender_mark(fiber->out_payload);
#ifdef BENDER_EV
    bender_mark(fiber->interrupt_value);
#endif
    /* Phase 1.1: the resumer link keeps a suspended fiber's resume party
     * alive across collections while swapped out. */
    if (fiber->resume_fiber) {
        bender_mark(bender_wrap_fiber(fiber->resume_fiber));
    }

    /* BUG 2: a completed fiber's stack frames are stale. The
     * completion minor frees the young garbage they reference
     * (frame->func/env), while the fiber struct itself stays
     * reachable until its own sweep -- a later mark re-walking the
     * frames read freed memory (ASAN: bender_mark_function
     * use-after-free at density; the crash's flip side was
     * "bender_hash on a freed abstract"). Nothing resumes a fiber in
     * a terminal status, so only resumable fibers walk their
     * frames; last_value/out_payload/env above stay marked for
     * everyone. */
    {
        BenderFiberStatus fst = bender_fiber_status(fiber);
        int walk_frames = !(BENDER_STATUS_DEAD == fst ||
                            BENDER_STATUS_ERROR == fst);
        if (walk_frames) {
    /* Mark values on the argument stack */
    bender_mark_many(fiber->data + fiber->stackstart,
                    fiber->stacktop - fiber->stackstart);

#ifdef BENDER_ASAN_UAF_TRACE
    if (NULL != fiber->data && __asan_address_is_poisoned(fiber->data)) {
#ifdef BENDER_WINDOWS
        __sanitizer_print_stack_trace();
#else
        void *bt[24];
        int n = backtrace(bt, 24);
        backtrace_symbols_fd(bt, n, 2);
#endif
    }
#endif
    i = fiber->frame;
    j = fiber->stackstart - BENDER_FRAME_SIZE;
    while (i > 0) {
        frame = (BenderStackFrame *)(fiber->data + i - BENDER_FRAME_SIZE);
        if (NULL != frame->func) {
#ifdef BENDER_ASAN_UAF_TRACE
            if (__asan_address_is_poisoned(frame->func)) {
                __sanitizer_print_stack_trace();
            }
#endif
            bender_mark_function(frame->func);
        }
        if (NULL != frame->env)
            bender_mark_funcenv(frame->env);
        /* Mark all values in the stack frame */
        bender_mark_many(fiber->data + i, j - i);
        j = i - BENDER_FRAME_SIZE;
        i = frame->prevframe;
    }
        }
    }

    if (fiber->env)
        bender_mark_table(fiber->env);

#ifdef BENDER_EV
    if (fiber->supervisor_channel) {
        bender_mark_abstract(fiber->supervisor_channel);
    }
    if (fiber->ev_stream) {
        bender_mark_abstract(fiber->ev_stream);
    }
    if (fiber->ev_callback) {
        BN_PUSH(fiber, 1); fiber->ev_callback(fiber, BENDER_ASYNC_EVENT_MARK); BN_POP();
    }
    /* Pending-registration reverse edge: parked fibers pin their
     * channels (see bender_ev_chanpends_mark). */
    bender_ev_chanpends_mark(fiber);

    /* Supervisor channel: fibers hold their sup channel outside any
     * Bender-visible value once wired (proc spawn, ev/go and tasklet
     * wiring set it directly). Threaded abstracts are refcounted, and
     * bender_sweep's registry pass decrefs every unvisited entry each
     * full collect — an unmarked sup therefore dies under a parked or
     * running fiber, and freed channel memory is reused as Bender
     * values (the premature-free UAF family: clobbered closure defs,
     * registry slots, ASAN run_vm read of a freed 132-byte channel).
     * Marking it with the fiber pins it for every collector: visited
     * entries are never decref'd, and the pass reclaims it on the
     * first full collect after the fiber dies. */
    if (NULL != fiber->supervisor_channel)
        bender_mark(bender_wrap_abstract(fiber->supervisor_channel));
#endif

    /* Explicit tail recursion */
    if (fiber->child) {
        fiber = fiber->child;
        goto recur;
    }
}

/* Erlang-parity messaging fix: see gc.h's declaration for the full
 * rationale and docs/internals/proc-lanes.md for the lldb evidence.
 * Sets ONLY the reachable bit -- no frame walk, no stack/env/child
 * recursion. Correct specifically for a scoped (fiber/process) minor's
 * defensive need: protect a QUEUED fiber's OWN block in case it
 * happens to live on the heap being swept, without taking on the
 * unrelated job of proving that fiber's own deep reachability (that
 * is whichever collection actually owns and sweeps it). NOT a
 * substitute for bender_mark_fiber in any context that needs real
 * reachability (bender_mark_roots / global minor / major must keep
 * using the full deep mark). */
void bender_gc_mark_fiber_shallow(BenderFiber *fiber) { BN_EDGE(BN_SHALLOW, bender_wrap_nil(), fiber);
    if (NULL == fiber || bender_gc_reachable(fiber)) return;
    bender_gc_mark(fiber);
}

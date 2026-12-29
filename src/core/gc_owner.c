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


/* AI-authored module split: object age and ownership. The young/old query, the
 * strict-mode environment dump, the owning-fiber query, the P-lanes code-cache
 * pinning family, the arena statistics, the page-info introspection entry
 * point and the pinning test hook. Moved verbatim from src/core/gc.c
 * (behavior-preserving refactor); see docs/internals/gc-module-map.md. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include <unistd.h>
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
#endif

/* Object age for GC purposes: young pages hold only young objects (see
 * the header comment); anything else counts as old. */
BENDERGC_PRIVATE int bender_slab_obj_old(void *ptr) {
    BenderSlabPage *page = bender_slab_page_for(ptr);
    if (NULL == page) return 1;
    return page->age >= BENDER_SLAB_OLD_AGE;
}

/* Debug (BENDER_TRACE_STRICT): dump a copied entry's funcenvs and the
 * slab-page ownership of table upvalues — where did the child's
 * captures land? */
void bender_strict_debug_envs(BenderFunction *copy) {
    for (int ei = 0; ei < copy->def->environments_length; ei++) {
        BenderFuncEnv *fe = copy->envs[ei];
        bender_eprintf("[copy-env] env#%d len=%d offset=%d",
                ei, fe->length, fe->offset);
        if (fe->offset <= 0 && NULL != fe->as.values) {
            for (int vi = 0; vi < fe->length && vi < 12; vi++) {
                Bender v = fe->as.values[vi];
                BenderType vt = bender_type(v);
                const char *tn = bender_type_names[vt];
                if (vt == BENDER_TABLE) {
                    BenderSlabPage *tp = bender_slab_page_for(
                            bender_unwrap_table(v));
                    BenderTable *tt = bender_unwrap_table(v);
                    bender_eprintf(" [v%d=table(count=%d proto=%p "
                            "page(owner=%d isolated=%d))]", vi,
                            tt->count, (void *) tt->proto,
                            (NULL != tp) ? (int) tp->owner : -1,
                            (NULL != tp) ? tp->isolated : -1);
                } else {
                    bender_eprintf(" [v%d=%s]", vi, tn);
                }
            }
        }
        bender_eprintf("\n");
    }
}

/* Step 1.3: owning fiber id for sweep filtering (0 = shared: mixed
 * pages, unowned pages, and malloc-large objects all read shared and
 * are spared by per-fiber sweeps). */
BENDERGC_PRIVATE uint32_t bender_slab_obj_owner(void *ptr) {
    BenderSlabPage *page = bender_slab_page_for(ptr);
    if (NULL == page) return 0;
    if (page->mixed) return 0;
    return page->owner;
}

/* C2 (AI-authored): the page half of bender_sweep_list's free filter,
 *   (!is_minor || !bender_slab_obj_old(ptr)) &&
 *   (0 == only_owner || bender_slab_obj_owner(ptr) == only_owner)
 * with one page lookup instead of one per query. Both queries read the same
 * page and nothing writes it in between, so the answer is identical.
 * e1 (docs/internals/gc-sweep-drain-design.md): the caller passes
 * page == bender_slab_page_for(ptr) (NULL for a large object), which it may
 * reuse from the previous object (BenderSweepPageCache); age, mixed and
 * owner are always read here, live. The caller asks only when a query is
 * asked (is_minor || only_owner): a global major needs no page at all. The
 * pointer-taking wrapper this replaced (bender_slab_obj_sweepable) had no
 * other caller. */
BENDERGC_PRIVATE int bender_slab_page_sweepable(BenderSlabPage *page, int is_minor,
                                                uint32_t only_owner) {
    if (is_minor && (NULL == page || page->age >= BENDER_SLAB_OLD_AGE)) return 0;
    if (0 != only_owner) {
        uint32_t owner = (NULL == page || page->mixed) ? 0 : page->owner;
        if (owner != only_owner) return 0;
    }
    return 1;
}

/* P-lanes code cache pinning (proc.c). A cached funcdef graph is immutable:
 * the producer refuses to cache any def that reaches mutable state, and the
 * lane installs exactly what the producer vetted. Instead of re-marking the
 * cache tables from every scoped collection (a fiber minor runs per actor, and
 * the tables can hold 64 lanes x 4096 graphs), the graph is pinned once, at
 * pin/install time, by flipping every slab page it occupies to MIXED. A mixed
 * page reads owner 0 (bender_slab_obj_owner), and owner-filtered sweeps --
 * fiber minors, per-proc majors, death reaping -- skip owner-0 blocks
 * regardless of marks, so no scoped sweep can free any part of the graph. The
 * tables are then marked only by global collections (bender_mark_roots).
 * owner=K -> mixed is the one-way transition this collector already makes on
 * cross-owner slot reuse (see the xfb bucket note above); its only cost is
 * that other blocks on those pages wait for a global collection. Malloc-large
 * blocks have no page and already read old/owner 0. */
/* Pages this VM flipped to mixed through code-cache pinning (diagnostic for
 * BENDER_GC_MAJOR_LOG; pages can also turn mixed by cross-owner reuse). */
BENDERGC_TLS_DEF(size_t, bender_gc_pin_flipped_pages, 0);

BENDERGC_PRIVATE void bender_gc_pin_obj_shared(void *obj) {
    BenderSlabPage *page = bender_slab_page_for(obj);
    if (NULL != page) {
        if (!page->mixed) bender_gc_pin_flipped_pages++;
        /* AI-authored: detach even a current page before making it shared.
         * The fiber cursor remains an ordinary listed cursor until rollover. */
#ifndef BENDER_NP_TEST_NO_MIXED_EXIT
        BENDER_NP_LIST_PAGE(bender_slab_state(), page); BENDER_NP_REMOVE_TEARDOWN(bender_slab_state(), page);
#endif
        page->mixed = 1;
    }
}

static void bender_gc_pin_def_shared(BenderFuncDef *def, int depth);

static void bender_gc_pin_value_shared(Bender x, int depth) {
    if (depth > 512) return;
    switch (bender_type(x)) {
        default:
            return;
        case BENDER_STRING:
        case BENDER_SYMBOL:
        case BENDER_KEYWORD:
            bender_gc_pin_obj_shared(bender_string_head(bender_unwrap_string(x)));
            return;
        case BENDER_TUPLE: {
            const Bender *t = bender_unwrap_tuple(x);
            bender_gc_pin_obj_shared(bender_tuple_head(t));
            for (int32_t i = 0; i < bender_tuple_length(t); i++)
                bender_gc_pin_value_shared(t[i], depth + 1);
            return;
        }
        case BENDER_STRUCT: {
            const BenderKV *st = bender_unwrap_struct(x);
            while (NULL != st) {
                bender_gc_pin_obj_shared(bender_struct_head(st));
                for (int32_t i = 0; i < bender_struct_capacity(st); i++) {
                    bender_gc_pin_value_shared(st[i].key, depth + 1);
                    bender_gc_pin_value_shared(st[i].value, depth + 1);
                }
                st = bender_struct_proto(st);
            }
            return;
        }
        case BENDER_FUNCTION: {
            BenderFunction *f = bender_unwrap_function(x);
            bender_gc_pin_obj_shared(f);
            if (NULL != f->def) bender_gc_pin_def_shared(f->def, depth + 1);
            return;
        }
        case BENDER_ABSTRACT:
            bender_gc_pin_obj_shared(bender_abstract_gcobject(bender_unwrap_abstract(x)));
            return;
    }
}

static void bender_gc_pin_def_shared(BenderFuncDef *def, int depth) {
    if (NULL == def || depth > 512) return;
    bender_gc_pin_obj_shared(def);
    if (def->name) bender_gc_pin_obj_shared(bender_string_head(def->name));
    if (def->source) bender_gc_pin_obj_shared(bender_string_head(def->source));
    for (int32_t i = 0; i < def->constants_length; i++)
        bender_gc_pin_value_shared(def->constants[i], depth + 1);
    if (def->symbolmap) {
        for (uint32_t i = 0; i < (uint32_t) def->symbolmap_length; i++)
            bender_gc_pin_obj_shared(bender_string_head(def->symbolmap[i].symbol));
    }
    for (int32_t i = 0; i < def->defs_length; i++)
        bender_gc_pin_def_shared(def->defs[i], depth + 1);
}

void bender_gc_pin_funcdef_shared(BenderFuncDef *def) {
    bender_gc_pin_def_shared(def, 0);
}

void bender_gc_arena_stats(BenderGcArenaStats *out) {
    memset(out, 0, sizeof(*out));
    out->compiled = bender_arena_compiled();
#ifdef BENDER_ARENA_ASAN
    out->asan_default_off = 1;
#endif
    out->budget_used = bender_arena_budget_used();
    out->budget_cap = bender_arena_budget_cap();
    out->os_resident = bender_arena_os_resident();
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss) return;
    out->on = ss->arena_on;
    out->reserve = ss->arena.reserve;
    out->hw = ss->arena.hw;
    out->committed = ss->arena.committed;
    out->refused = ss->arena.refused;
    out->commit_fail = ss->arena.commit_fail;
    out->free_pages = ss->arena.free_pages;
    out->trimmed_units = ss->arena.trimmed_units;
    out->trim_unit = ss->arena.unit;
    out->trims = ss->arena.trims;
    out->untrims = ss->arena.untrims;
    out->trim_method = ss->arena.method;
    out->pool_pages = ss->pool_stats.pages;
    out->stack_slots = ss->stack_slots;
    out->stack_shrinks = ss->stack_shrinks;
    out->stack_shrink_bytes = ss->stack_shrink_bytes;
    out->stack_windows = ss->stack_windows.live;
    out->stack_window_allocs = ss->stack_windows.allocs;
    out->stack_window_grows = ss->stack_windows.grows_in_place;
    out->stack_window_trimmed = ss->stack_windows.trimmed_bytes;
    for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
        for (BenderSlabPage *p = ss->pages[i]; NULL != p; p = p->next) {
            uintptr_t off = (uintptr_t) p - (uintptr_t) ss->arena.base;
            if (NULL != ss->arena.base && off < ss->arena.hw) out->listed_pages++;
            else out->fallback_pages++;
        }
    }
}

int bender_gc_page_info(void *obj, uint32_t *owner, int *mixed, int *old) {
    BenderSlabPage *page = bender_slab_page_for(obj);
    if (NULL == page) return 0;
    *owner = page->owner;
    *mixed = page->mixed ? 1 : 0;
    *old = page->age >= BENDER_SLAB_OLD_AGE;
    return 1;
}

/* Test hook for the pinned-page variant of the owner-0 barrier test: make a
 * heap value's page shared exactly as code-cache pinning does. */
void bender_gc_pin_obj_shared_for_test(void *obj) {
    bender_gc_pin_obj_shared(obj);
}

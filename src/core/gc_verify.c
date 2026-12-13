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


/* AI-authored module split: the minor-mode verifiers. The young-edge verifier
 * that walks every heap object after minor marking, and the minor verifier
 * that drives it under BENDER_GC_VERIFY. Both are development-only, reached
 * through an env flag. Moved verbatim from src/core/gc.c
 * (behavior-preserving refactor); see docs/internals/gc-module-map.md. */

#ifndef BENDER_AMALG
#include "features.h"
#include <bender.h>
#include "state.h"
#include <unistd.h>
#include "symcache.h"
#include "gc.h"
#include "gc_internal.h"
#include "gc_young.h"
#include "proc.h"
#include "util.h"
#include "fiber.h"
#include "ev.h"
#include "vector.h"
#include "compile.h"
#include "arena.h"
#include "record.h"
#endif

/* Minor-mode edge verifier (Phase 2b-iii debugging, env-gated via
 * BENDER_GC_VERIFY=1): after minor marking, walk every heap object and
 * check that each young heap object reachable through a live edge is
 * marked. Reports the holder type and aborts on the first miss (a missed
 * barrier edge or a wrongly skipped container). Expensive: development
 * use only. */
static int bender_gc_verify_young_marked(const char *holder, Bender v) {
    BenderType t = bender_type(v);
    BenderGCObject *m = NULL;
    switch (t) {
        default:
            return 1;
        case BENDER_FIBER:
            m = (BenderGCObject *) bender_unwrap_fiber(v);
            break;
        case BENDER_STRING:
        case BENDER_SYMBOL:
        case BENDER_KEYWORD:
            m = (BenderGCObject *) bender_string_head(bender_unwrap_string(v));
            break;
        case BENDER_ARRAY:
            m = (BenderGCObject *) bender_unwrap_array(v);
            break;
        case BENDER_TABLE:
            m = (BenderGCObject *) bender_unwrap_table(v);
            break;
        case BENDER_STRUCT:
            m = (BenderGCObject *) bender_struct_head(bender_unwrap_struct(v));
            break;
        case BENDER_TUPLE:
            m = (BenderGCObject *) bender_tuple_head(bender_unwrap_tuple(v));
            break;
        case BENDER_BUFFER:
            m = (BenderGCObject *) bender_unwrap_buffer(v);
            break;
        case BENDER_FUNCTION:
            m = (BenderGCObject *) bender_unwrap_function(v);
            break;
        case BENDER_ABSTRACT:
            m = bender_abstract_gcobject(bender_unwrap_abstract(v));
            break;
    }
    if (NULL == m) return 1;
    BenderSlabPage *page = bender_slab_page_for(m);
    if (NULL == page || page->age >= BENDER_SLAB_OLD_AGE) return 1;
    if (bender_gc_reachable(m)) return 1;
    fprintf(stderr, "gc-verify: young unmarked %p via %s\n", (void *) m, holder);
    return 0;
}

static void bender_gc_verify_record_ref(void *ctx, Bender v) {
    if (!bender_gc_verify_young_marked("record-field", v)) *(int *) ctx = 1;
}

/* AI-authored (nursery Step 1): one holder's edges, shared by the listed pass and the
 * young pass of bender_gc_verify_minor. */
static void bender_gc_verify_holder(BenderGCObject *m, int check_old, int *badp) {
    /* Only live holders matter: an unmarked holder's subgraph is
     * garbage as a whole (its young referents are correctly
     * unmarked too). Disabled objects are always kept+traversed,
     * so their edges count as live. */
    if (!(bender_gc_reachable(m) || (m->flags & BENDER_MEM_DISABLED)) &&
            !(check_old && bender_slab_obj_old(m))) return;
    int32_t type = m->flags & BENDER_MEM_TYPEBITS;
    if (type == BENDER_MEMORY_TABLE || type == BENDER_MEMORY_TABLE_WEAKK ||
            type == BENDER_MEMORY_TABLE_WEAKV || type == BENDER_MEMORY_TABLE_WEAKKV) {
        BenderTable *t = (BenderTable *) m;
        if (t->proto) {
            if (!bender_gc_verify_young_marked("table-proto", bender_wrap_table(t->proto))) *badp = 1;
        }
        BenderKV *end = t->data + t->capacity;
        /* Weak edges are not marking edges (bender_mark_table): a
         * young weak referent may be unmarked and quarantined; the
         * next major's weak-drop clears the entry before the
         * quarantine drains. */
        int weak_keys = (type == BENDER_MEMORY_TABLE_WEAKK || type == BENDER_MEMORY_TABLE_WEAKKV);
        int weak_vals = (type == BENDER_MEMORY_TABLE_WEAKV || type == BENDER_MEMORY_TABLE_WEAKKV);
        for (BenderKV *kv = t->data; kv < end; kv++) {
            if (!weak_keys && !bender_gc_verify_young_marked("table-key", kv->key)) *badp = 1;
            if (!weak_vals && !bender_gc_verify_young_marked("table-value", kv->value)) *badp = 1;
        }
    } else if (type == BENDER_MEMORY_RECORD) {
        /* AI-authored: record :value fields (gc_record.c). */
        int rbad = 0;
        bender_record_each_ref((char *) m + sizeof(BenderGCObject),
                               bender_gc_verify_record_ref, &rbad);
        if (rbad) *badp = 1;
    } else if (type == BENDER_MEMORY_ARRAY) {
        BenderArray *a = (BenderArray *) m;
        for (int32_t i = 0; i < a->count; i++) {
            if (!bender_gc_verify_young_marked("array-elem", a->data[i])) *badp = 1;
        }
    } else if (type == BENDER_MEMORY_TUPLE) {
        BenderTupleHead *th = (BenderTupleHead *) m;
        for (int32_t i = 0; i < th->length; i++) {
            if (!bender_gc_verify_young_marked("tuple-elem", th->data[i])) *badp = 1;
        }
    } else if (type == BENDER_MEMORY_STRUCT) {
        BenderStructHead *sh = (BenderStructHead *) m;
        for (int32_t i = 0; i < sh->length; i++) {
            if (!bender_gc_verify_young_marked("struct-key", sh->data[i].key)) *badp = 1;
            if (!bender_gc_verify_young_marked("struct-value", sh->data[i].value)) *badp = 1;
        }
    } else if (type == BENDER_MEMORY_FIBER) {
        BenderFiber *f = (BenderFiber *) m;
        if (f->data) {
            for (int32_t i = f->stackstart; i < f->stacktop; i++) {
                if (!bender_gc_verify_young_marked("fiber-slot", f->data[i])) *badp = 1;
            }
        }
        if (f->env) {
            if (!bender_gc_verify_young_marked("fiber-env", bender_wrap_table(f->env))) *badp = 1;
        }
        if (f->child) {
            if (!bender_gc_verify_young_marked("fiber-child", bender_wrap_fiber(f->child))) *badp = 1;
        }
        if (!bender_gc_verify_young_marked("fiber-last", f->last_value)) *badp = 1;
        if (!bender_gc_verify_young_marked("fiber-in", f->in_value)) *badp = 1;
        if (!bender_gc_verify_young_marked("fiber-out", f->out_payload)) *badp = 1;
    } else if (type == BENDER_MEMORY_FUNCTION) {
        /* envs are raw pointers, always followed by mark_function
         * (functions are never gated); env objects themselves are
         * walked independently below. Nothing to check here. */
    } else if (type == BENDER_MEMORY_FUNCDEF) {
        BenderFuncDef *def = (BenderFuncDef *) m;
        for (int32_t i = 0; i < def->constants_length; i++) {
            if (!bender_gc_verify_young_marked("funcdef-const", def->constants[i])) *badp = 1;
        }
    } else if (type == BENDER_MEMORY_FUNCENV) {
        BenderFuncEnv *env = (BenderFuncEnv *) m;
        if (env->offset == 0 && env->as.values) {
            for (int32_t i = 0; i < env->length; i++) {
                if (!bender_gc_verify_young_marked("funcenv-value", env->as.values[i])) *badp = 1;
            }
        }
    }
}

typedef struct { int check_old; int *bad; } BenderYoungVerifyCtx;
static void bender_gc_verify_young_holder(BenderGCObject *m, BenderSlabPage *page, void *ctx) {
    BenderYoungVerifyCtx *y = (BenderYoungVerifyCtx *) ctx;
    (void) page;
    bender_gc_verify_holder(m, y->check_old, y->bad);
}

BENDERGC_PRIVATE int bender_gc_verify_minor(void) {
    int bad = 0;
    /* NOTE: bender_vm.blocks etc. are void* in the struct; cast through.
     * P3.5b Slice A: holders also live in per-fiber lists (pass ==
     * nfib covers the globals). */
    BenderSlabState *vss = (BenderSlabState *) bender_vm.slab_state;
    size_t nfib = (NULL != vss) ? vss->fibers_count : 0;
    /* Which unmarked holders can still be live. The marker traverses every
     * object it reaches and stamps it, except a container the minor gate
     * prunes (bender_gc_minor_skip: an old, clean slab array), which it
     * reaches but leaves unstamped. So when this minor pruned nothing, an
     * unstamped holder was not reached and is garbage: its young referents
     * are correctly unmarked, whatever its age. When something was pruned,
     * a live holder may sit below a pruned array unstamped, and every old
     * holder is checked as before. That fallback is conservative and can
     * report garbage: objects on the malloc large path (> 512 B) have no
     * slab page and count as old from birth, so a dropped large struct of
     * fresh keywords (proc/lanes-stats returns one) reads as an old holder
     * of young unmarked keys. */
    int check_old = (bender_gc_minor_pruned > 0) || BENDER_GC_VERIFY_OLD_HOLDERS_ON();
    for (size_t pass = 0; pass <= nfib; pass++) {
    void *heads[3];
    if (pass == nfib) {
        heads[0] = bender_vm.blocks;
        heads[1] = bender_vm.string_blocks;
        heads[2] = bender_vm.weak_blocks;
    } else {
        BenderFiber *vf = vss->fibers[pass];
        heads[0] = vf->heap_lists[0];
        heads[1] = vf->heap_lists[1];
        heads[2] = vf->heap_lists[2];
    }
    for (int h = 0; h < 3; h++) {
        for (BenderGCObject *m = (BenderGCObject *) heads[h]; NULL != m; m = m->data.next)
            bender_gc_verify_holder(m, check_old, &bad);
    }
    }
    {
        BenderYoungVerifyCtx yctx = { check_old, &bad };
        bender_young_each(bender_gc_verify_young_holder, &yctx);
    }
    return bad;
}

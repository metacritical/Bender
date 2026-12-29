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

/* AI-authored (G1 Step 5, docs/internals/gc-generational-step5-design.md
 * section 3): the remembered log. A per-VM vector of old objects that may
 * hold a reference to a non-old heap object, deduplicated by the REMEMBERED
 * header bit, plus the child walker shared with the verifiers.
 *
 * Invariant G: every old object that holds a reference to a non-old heap
 * object has REMEMBERED set and is in the log.
 *
 * Overflow (design 3.2): REMEMBERED is set only together with a successful
 * append. A failed append (the cap reached, or the grow failed) clears the
 * bit and sets rem_overflow; while it is set nothing is logged, and the next
 * collection must be a major, whose rebuild assigns REMEMBERED on every old
 * object. Nothing sets BENDER_MEM_OLD before Step 5.4, so at run time the log
 * stays empty until then. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include <bender-native-alloc.h>
#include "state.h"
#include "gc.h"
#include "gc_internal.h"
#include "fiber.h"
#include "record.h"
#include "gc_gen_barrier.h"
#endif

/* Initial capacity (8 KiB on LP64) and the cap max(64 Ki, old_blocks): the
 * log never holds more than every old object (the REMEMBERED bit dedupes),
 * so the cap bounds it at 8 bytes per old object and overflows only when a
 * grow fails. AI-authored (G1 Step 5.4, remedy (a) of appendix C.11): the
 * design's old_blocks / 4 overflowed on sticky entries (old holders of
 * never-old proc handles), which a major cannot repair, so every following
 * collection became a major (wave 1M: 7 majors instead of 4). A test build may pin the cap with -DBENDER_GEN_TEST_REM_CAP. */
#define BENDER_GEN_REM_INITIAL ((size_t) 1024)
#define BENDER_GEN_REM_MIN_CAP ((size_t) 65536)

static size_t bender_gen_rem_cap(const BenderSlabState *ss) {
#ifdef BENDER_GEN_TEST_REM_CAP
    (void) ss;
    return (size_t) BENDER_GEN_TEST_REM_CAP;
#else
    return ss->old_blocks > BENDER_GEN_REM_MIN_CAP ? ss->old_blocks : BENDER_GEN_REM_MIN_CAP;
#endif
}

/* Append c, growing by doubling up to the cap. 0 when the log is full or the
 * grow failed. Raw realloc: never collects. */
static int bender_gen_rem_append(BenderSlabState *ss, BenderGCObject *c) {
    if (ss->rem_count == ss->rem_cap) {
        size_t cap = bender_gen_rem_cap(ss);
        if (ss->rem_cap >= cap) return 0;
        size_t ncap = ss->rem_cap ? ss->rem_cap * 2 : BENDER_GEN_REM_INITIAL;
        if (ncap > cap) ncap = cap;
        BenderGCObject **grown = bender_realloc(ss->rem, ncap * sizeof(BenderGCObject *));
        if (NULL == grown) return 0;
        ss->rem = grown;
        ss->rem_cap = ncap;
    }
    ss->rem[ss->rem_count++] = c;
    if (ss->rem_count > ss->rem_peak) ss->rem_peak = ss->rem_count;
    return 1;
}

/* Log an old object: set REMEMBERED and append. Out of line, called by the
 * barrier once per holder per minor cycle (gc_gen_barrier.h). */
void bender_gc_remember(BenderGCObject *c) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss || ss->rem_overflow) return;
    if (c->flags & BENDER_MEM_REMEMBERED) return;
#ifdef BENDER_GEN_TEST_STALE_REMEMBERED
    c->flags |= BENDER_MEM_REMEMBERED; /* mutant: the bit is set before the append */
#endif
    if (!bender_gen_rem_append(ss, c)) {
#ifndef BENDER_GEN_TEST_STALE_REMEMBERED
        c->flags &= ~BENDER_MEM_REMEMBERED;
#endif
        ss->rem_overflow = 1;
        return;
    }
    c->flags |= BENDER_MEM_REMEMBERED;
}

/* The exported entry generated native code calls after a scratch-tuple copy
 * into an old, unremembered array (bender-native-alloc.h). */
BENDER_API void bender_native_gc_remember(void *gcobject) {
    bender_gc_remember((BenderGCObject *) gcobject);
}

/* Major start (design 4.6 step 1): forget the entries and any work list a
 * minor left detached (a longjmp out of it, review item 1); the bits are
 * reassigned by the rebuild (bender_gc_rem_assign). */
void bender_gc_rem_drop(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss) return;
    ss->rem_count = 0;
    bender_free(ss->rem_work);
    ss->rem_work = NULL;
    ss->rem_work_count = 0;
    ss->rem_detached = 0;
}

/* Minor start (design 3.3): move the log to ss->rem_work, the minor's work
 * list, and install an empty one. rem_detached stays set until
 * bender_gc_rem_filter has installed the new log, so a longjmp out of the
 * minor leaves the next collection to be a major (the design's insurance,
 * kept apart from rem_overflow so that tenure logging during the minor still
 * appends). The work list stays in ss, where a major frees it. */
void bender_gc_rem_detach(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss) return;
    bender_free(ss->rem_work);
    ss->rem_work = ss->rem;
    ss->rem_work_count = ss->rem_count;
    ss->rem = NULL;
    ss->rem_count = 0;
    ss->rem_cap = 0;
    ss->rem_detached = 1;
}

/* 1 if h holds a non-old child that can never be tenured (design 3.4,
 * gcstats :rem-sticky). */
static int bender_gen_child_never_old(void *ctx, BenderGCObject *holder, BenderGCObject *child) {
    (void) ctx;
    (void) holder;
    if (child->flags & BENDER_MEM_OLD) return 0;
    int32_t type = child->flags & BENDER_MEM_TYPEBITS;
    return type == BENDER_MEMORY_FIBER || type == BENDER_MEMORY_ABSTRACT ||
           type == BENDER_MEMORY_THREADED_ABSTRACT || type >= BENDER_MEMORY_TABLE_WEAKK ||
           (child->flags & (BENDER_MEM_DISABLED | BENDER_MEM_ISOLATED)) != 0 ||
           (type == BENDER_MEMORY_FUNCENV && ((BenderFuncEnv *) child)->offset != 0);
}

/* Keep h (bit set, appended to the new log) if it still holds a non-old
 * child, else clear its bit. A failed append clears the bit and overflows. */
static void bender_gen_rem_keep_or_clear(BenderSlabState *ss, BenderGCObject *h) {
#ifndef BENDER_GEN_TEST_FILTER_DROP_ALL
    if (!ss->rem_overflow && bender_gc_holder_has_young(h)) {
        if (bender_gen_rem_append(ss, h)) {
            if (bender_gen_each_child(h, bender_gen_child_never_old, NULL)) ss->rem_sticky++;
            return;
        }
        ss->rem_overflow = 1;
    }
#else
    (void) ss;
#endif
    h->flags &= ~BENDER_MEM_REMEMBERED;
}

/* End of minor (design 3.3): filter the detached work list and everything
 * appended during the minor, after every tenure decision. Frees the work
 * list and clears rem_detached. */
void bender_gc_rem_filter(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss) return;
    BenderGCObject **work = ss->rem_work;
    size_t count = ss->rem_work_count;
    BenderGCObject **mid = ss->rem;
    size_t mid_count = ss->rem_count;
    ss->rem_work = NULL;
    ss->rem_work_count = 0;
    ss->rem = NULL;
    ss->rem_count = 0;
    ss->rem_cap = 0;
    ss->rem_sticky = 0;
    for (size_t i = 0; i < count; i++) bender_gen_rem_keep_or_clear(ss, work[i]);
    /* AI-authored (5.4 review item 3): the `mid` entries were appended after
     * the detach, so this minor never traced their children; keeping them is
     * sound because nothing can append between the detach and the sweep
     * except a barrier run by an abstract's gcmark hook (or a finalizer)
     * during this collection. Only a young value stored by such a hook,
     * reachable only through that old holder and not otherwise marked,
     * could be freed while its holder stays logged; no in-tree hook stores
     * a fresh young value into an old object. In 5.4 minors tenure nothing,
     * so tenure logging does not append here; from 5.5 a tenured holder's
     * children are all marked (it was marked), which makes keeping it sound. */
    for (size_t i = 0; i < mid_count; i++) bender_gen_rem_keep_or_clear(ss, mid[i]);
    bender_free(work);
    bender_free(mid);
    ss->rem_detached = 0;
}

/* The major rebuild for one old object (design 4.6 step 6): REMEMBERED is
 * assigned, set with an append when h holds a non-old child, cleared
 * otherwise. The caller cleared rem_count and rem_overflow first; a failed
 * append clears the bit and leaves rem_overflow set (the next collection is
 * a major again). */
void bender_gc_rem_assign(BenderGCObject *h) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (!ss->rem_overflow && bender_gc_holder_has_young(h)) {
        if (bender_gen_rem_append(ss, h)) {
            h->flags |= BENDER_MEM_REMEMBERED;
            return;
        }
        ss->rem_overflow = 1;
    }
    h->flags &= ~BENDER_MEM_REMEMBERED;
}

/* Teardown (design 3.3). */
void bender_gc_rem_free(void *slab_state) {
    BenderSlabState *ss = (BenderSlabState *) slab_state;
    bender_free(ss->rem);
    ss->rem = NULL;
    ss->rem_count = 0;
    ss->rem_cap = 0;
    bender_free(ss->rem_work);
    ss->rem_work = NULL;
    ss->rem_work_count = 0;
    ss->rem_overflow = 0;
    ss->rem_detached = 0;
}

/* ------------------------------------------------------------------------
 * The child walker (design 3.3, 3.4, 4.2): the heap objects h references
 * through marking edges, in the shape of h's marker in gc_mark.c. Weak
 * edges are not marking edges. A closure environment is walked only when it
 * is detached (offset == 0); for any other offset its union holds a fiber,
 * whose values are marked as the fiber's. Fibers and abstracts are never old
 * (design 3.4), so their children are not walked. fn returns nonzero to
 * stop; the walk then returns that value.
 * ---------------------------------------------------------------------- */
typedef struct {
    BenderGenChildFn fn;
    void *ctx;
    BenderGCObject *holder;
    int stop;
} BenderGenRecordWalk;

static void bender_gen_record_child(void *ctx, Bender v) {
    BenderGenRecordWalk *w = (BenderGenRecordWalk *) ctx;
    if (w->stop) return;
    BenderGCObject *c = bender_gc_value_header(v);
    if (NULL != c) w->stop = w->fn(w->ctx, w->holder, c);
}

#define BENDER_GEN_VISIT(child) do { \
        BenderGCObject *c_ = (child); \
        if (NULL != c_) { int r_ = fn(ctx, h, c_); if (r_) return r_; } \
    } while (0)
#define BENDER_GEN_VISIT_VALUE(v) BENDER_GEN_VISIT(bender_gc_value_header(v))

int bender_gen_each_child(BenderGCObject *h, BenderGenChildFn fn, void *ctx) {
    int32_t type = h->flags & BENDER_MEM_TYPEBITS;
    switch (type) {
        case BENDER_MEMORY_ARRAY: {
            BenderArray *a = (BenderArray *) h;
            for (int32_t i = 0; i < a->count; i++) BENDER_GEN_VISIT_VALUE(a->data[i]);
            return 0;
        }
        case BENDER_MEMORY_TUPLE: {
            BenderTupleHead *th = (BenderTupleHead *) h;
            for (int32_t i = 0; i < th->length; i++) BENDER_GEN_VISIT_VALUE(th->data[i]);
            return 0;
        }
        case BENDER_MEMORY_TABLE:
        case BENDER_MEMORY_TABLE_WEAKK:
        case BENDER_MEMORY_TABLE_WEAKV:
        case BENDER_MEMORY_TABLE_WEAKKV: {
            BenderTable *t = (BenderTable *) h;
            int keys = type == BENDER_MEMORY_TABLE || type == BENDER_MEMORY_TABLE_WEAKV;
            int vals = type == BENDER_MEMORY_TABLE || type == BENDER_MEMORY_TABLE_WEAKK;
            if (keys || vals) {
                for (int32_t i = 0; i < t->capacity; i++) {
                    if (keys) BENDER_GEN_VISIT_VALUE(t->data[i].key);
                    if (vals) BENDER_GEN_VISIT_VALUE(t->data[i].value);
                }
            }
#ifndef BENDER_GEN_TEST_EDGE_DROP
            if (NULL != t->proto) BENDER_GEN_VISIT((BenderGCObject *) t->proto);
#endif
            return 0;
        }
        case BENDER_MEMORY_STRUCT: {
            BenderStructHead *sh = (BenderStructHead *) h;
            for (int32_t i = 0; i < sh->capacity; i++) {
                BENDER_GEN_VISIT_VALUE(sh->data[i].key);
                BENDER_GEN_VISIT_VALUE(sh->data[i].value);
            }
            if (NULL != sh->proto) BENDER_GEN_VISIT((BenderGCObject *) bender_struct_head(sh->proto));
            return 0;
        }
        case BENDER_MEMORY_FUNCTION: {
            BenderFunction *f = (BenderFunction *) h;
            if (NULL == f->def) return 0; /* partially constructed */
            for (int32_t i = 0; i < f->def->environments_length; i++)
                BENDER_GEN_VISIT((BenderGCObject *) f->envs[i]);
            BENDER_GEN_VISIT((BenderGCObject *) f->def);
            return 0;
        }
        case BENDER_MEMORY_FUNCENV: {
            BenderFuncEnv *env = (BenderFuncEnv *) h;
            if (env->offset != 0 || NULL == env->as.values) return 0;
            for (int32_t i = 0; i < env->length; i++) BENDER_GEN_VISIT_VALUE(env->as.values[i]);
            return 0;
        }
        case BENDER_MEMORY_FUNCDEF: {
            BenderFuncDef *def = (BenderFuncDef *) h;
            for (int32_t i = 0; i < def->constants_length; i++) BENDER_GEN_VISIT_VALUE(def->constants[i]);
            for (int32_t i = 0; i < def->defs_length; i++) BENDER_GEN_VISIT((BenderGCObject *) def->defs[i]);
            if (NULL != def->source) BENDER_GEN_VISIT((BenderGCObject *) bender_string_head(def->source));
            if (NULL != def->name) BENDER_GEN_VISIT((BenderGCObject *) bender_string_head(def->name));
            if (NULL != def->symbolmap) {
                for (int32_t i = 0; i < def->symbolmap_length; i++)
                    BENDER_GEN_VISIT((BenderGCObject *) bender_string_head(def->symbolmap[i].symbol));
            }
            return 0;
        }
        case BENDER_MEMORY_RECORD: {
            BenderGenRecordWalk w = { fn, ctx, h, 0 };
            bender_record_each_ref((char *) h + sizeof(BenderGCObject), bender_gen_record_child, &w);
            return w.stop;
        }
        default:
            /* Strings, symbols and buffers hold no references; fibers,
             * abstracts and weak arrays are never old. */
            return 0;
    }
}

#undef BENDER_GEN_VISIT_VALUE
#undef BENDER_GEN_VISIT

static int bender_gen_child_not_old(void *ctx, BenderGCObject *holder, BenderGCObject *child) {
    (void) ctx;
    (void) holder;
    return !(child->flags & BENDER_MEM_OLD);
}

/* 1 if h references a heap object without OLD (the filter's and the
 * rebuild's test, design 3.3 and 4.6). */
int bender_gc_holder_has_young(BenderGCObject *h) {
    return bender_gen_each_child(h, bender_gen_child_not_old, NULL);
}

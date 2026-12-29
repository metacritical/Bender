/* AI-authored: the core/lazy-seq abstract type behind the Clojure-style
 * lazy sequences (src/clj/lazy.ben, docs/clojure-style.md).
 *
 * A lazy seq is an iterable abstract: `next`/`get` hand out integer
 * positions, so every function that already walks the generic `next` + `in`
 * protocol (each, map, filter, take, drop, take-while, reduce, ...) accepts
 * one unchanged. Elements are produced on demand by a step function,
 * `(step self)`, which returns the next element, `self` to say the sequence
 * has ended, or the result of `(lazy-seq/splice self tail)` to say "the rest
 * of me is the whole of lazy seq `tail`". Each element is computed at most
 * once and cached, so a seq may be traversed any number of times.
 *
 * Splicing is what keeps the recursive idiom
 *   (defn nat [n] (lazy-seq (cons n (nat (inc n)))))
 * linear. A spliced seq keeps its own already-realized elements and then
 * forwards: elements it has not realized are read from the target through an
 * iterative walk and copied into its own cache, after which it points
 * straight at the frontier it reached, so the intermediate seqs become
 * garbage. A splice cycle is detected during the walk and raised.
 *
 * This file is the cache. It never runs a step itself: steps run as
 * ordinary calls made by the puller (lazyseq_pull.c), so a deep chain of
 * nested seqs costs interpreter frames, not C stack, steps run with the GC
 * free to collect, and a step may yield or be preempted like any code.
 *
 * The cache is a malloc'd Bender vector owned by the abstract: gcmark marks
 * it and gc frees it.
 * SPDX-License-Identifier: MIT */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "util.h"
#include "lazyseq.h"
#endif

#include <stdio.h>
#include <stdint.h>

static int lazyseq_gc(void *p, size_t len) {
    BenderLazySeq *ls = (BenderLazySeq *) p;
    (void) len;
    bender_free(ls->items);
    ls->items = NULL;
    return 0;
}

static int lazyseq_gcmark(void *p, size_t len) {
    BenderLazySeq *ls = (BenderLazySeq *) p;
    (void) len;
    if (ls->step)
        bender_mark(bender_wrap_function(ls->step));
    if (ls->fwd)
        bender_mark(bender_wrap_abstract(ls->fwd));
    if (ls->pending)
        bender_mark(bender_wrap_abstract(ls->pending));
    if (ls->owner)
        bender_mark(bender_wrap_fiber(ls->owner));
    for (int32_t i = 0; i < ls->count; i++)
        bender_mark(ls->items[i]);
    return 0;
}

static void lazyseq_push(BenderLazySeq *ls, Bender v) {
    if (ls->count == ls->cap) {
        int32_t cap;
        Bender *items;
        if (ls->cap >= INT32_MAX / 2) {
            if (ls->cap == INT32_MAX) bender_panic("lazy-seq too long");
            cap = INT32_MAX;
        } else {
            cap = ls->cap ? ls->cap * 2 : 8;
        }
        if ((size_t) cap > SIZE_MAX / sizeof(Bender)) bender_panic("lazy-seq too long");
        items = (Bender *) bender_realloc(ls->items, (size_t) cap * sizeof(Bender));
        if (NULL == items) {
            BENDER_OUT_OF_MEMORY;
        }
        ls->items = items;
        ls->cap = cap;
    }
    ls->items[ls->count++] = v;
}

static void lazyseq_finish(BenderLazySeq *ls) {
    ls->done = 1;
    ls->step = NULL;
    ls->fwd = NULL;
}

void bender_lazyseq_store(BenderLazySeq *t, Bender out) {
    BenderLazySeq *pending = t->pending;
    t->pending = NULL;
    if (bender_checktype(out, BENDER_ABSTRACT)) {
        /* AI-authored: (lazy-seq/splice self self) defines a seq as itself. */
        if (pending == t && bender_unwrap_abstract(out) == (BenderAbstract) t)
            bender_panic("lazy-seq splice cycle: the sequence is defined as itself");
        if (bender_unwrap_abstract(out) == (BenderAbstract) t) {
            lazyseq_finish(t);
            return;
        }
        if (pending && bender_unwrap_abstract(out) == (BenderAbstract) pending) {
            t->fwd = pending;
            t->step = NULL;
            t->off = -t->count;
            return;
        }
    }
    lazyseq_push(t, out);
}

/* Find element `*jp` of `*tp` along the splice chain without running a
 * step. Returns 1 with the element in *out (and *tp, *jp at the seq that
 * holds it), 0 if the chain ended, or 2 with *tp at the seq whose step must
 * run. Brent's algorithm bounds a walk around a splice cycle. */
static int lazyseq_walk(BenderLazySeq **tp, int32_t *jp, Bender *out) {
    BenderLazySeq *t = *tp;
    BenderLazySeq *mark = t;
    int32_t j = *jp;
    int32_t hops = 0, power = 1;
    for (;;) {
        if (j < t->count) {
            *out = t->items[j];
            *tp = t;
            *jp = j;
            return 1;
        }
        if (t->done) return 0;
        if (!t->fwd) {
            *tp = t;
            *jp = j;
            return 2;
        }
        j += t->off;
        t = t->fwd;
        if (t == mark) bender_panic("lazy-seq splice cycle: the sequence is defined as itself");
        if (++hops == power) {
            mark = t;
            power <<= 1;
            hops = 0;
        }
    }
}

BenderLazySeq *bender_lazyseq_fill_nostep(BenderLazySeq *ls, int32_t upto) {
    while (ls->count <= upto && !ls->done) {
        BenderLazySeq *t;
        int32_t j;
        Bender v;
        int r;
        if (!ls->fwd) return ls;
        t = ls->fwd;
        j = ls->count + ls->off;
        r = lazyseq_walk(&t, &j, &v);
        if (r == 0) {
            lazyseq_finish(ls);
            break;
        }
        if (r == 2) {
            /* Point at the frontier so the next walk is short. */
            ls->fwd = t;
            ls->off = j - ls->count;
            return t;
        }
        lazyseq_push(ls, v);
        ls->fwd = t;
        ls->off = j - (ls->count - 1);
    }
    return NULL;
}

int32_t bender_lazyseq_want(Bender key, int mode) {
    if (mode == BENDER_LAZY_NEXT) {
        int32_t i;
        if (bender_checktype(key, BENDER_NIL)) return 0;
        if (!bender_checkint(key)) return -1;
        i = bender_unwrap_integer(key);
        if (i < 0 || i == INT32_MAX) return -1;
        return i + 1;
    }
    if (!bender_checkint(key)) return -1;
    return bender_unwrap_integer(key) < 0 ? -1 : bender_unwrap_integer(key);
}

/* Realize position `upto` from C if a step is needed. */
static void lazyseq_fill(BenderLazySeq *ls, int32_t upto) {
    if (upto >= 0 && bender_lazyseq_fill_nostep(ls, upto))
        bender_lazyseq_realize_c(ls, upto);
}

static int lazyseq_get(void *p, Bender key, Bender *out) {
    BenderLazySeq *ls = (BenderLazySeq *) p;
    int32_t i = bender_lazyseq_want(key, BENDER_LAZY_GET);
    if (i < 0) return 0;
    lazyseq_fill(ls, i);
    if (i >= ls->count) return 0;
    *out = ls->items[i];
    return 1;
}

/* Only lazy-seq/pull writes, with its private store key (lazyseq_pull.c). */
static void lazyseq_put(void *p, Bender key, Bender value) {
    if (!bender_lazyseq_put_store((BenderLazySeq *) p, key, value))
        bender_panic("cannot put into a lazy-seq");
}

static Bender lazyseq_next(void *p, Bender key) {
    BenderLazySeq *ls = (BenderLazySeq *) p;
    int32_t i = bender_lazyseq_want(key, BENDER_LAZY_NEXT);
    if (i < 0) return bender_wrap_nil();
    lazyseq_fill(ls, i);
    return i < ls->count ? bender_wrap_integer(i) : bender_wrap_nil();
}

const int bender_lazyseq_pending_mark = 0;

Bender bender_lazyseq_next_vm(void *abst, Bender key) {
    BenderLazySeq *ls = (BenderLazySeq *) abst;
    int32_t i = bender_lazyseq_want(key, BENDER_LAZY_NEXT);
    if (i < 0) return bender_wrap_nil();
    if (bender_lazyseq_fill_nostep(ls, i)) return bender_wrap_pointer((void *) &bender_lazyseq_pending_mark);
    return i < ls->count ? bender_wrap_integer(i) : bender_wrap_nil();
}

BenderLazySeq *bender_lazyseq_vm_target(Bender ds, Bender key, int mode) {
    int32_t i;
    if (bender_abstract_type(bender_unwrap_abstract(ds)) != &bender_lazyseq_type) return NULL;
    i = bender_lazyseq_want(key, mode);
    if (i < 0) return NULL;
    return bender_lazyseq_fill_nostep((BenderLazySeq *) bender_unwrap_abstract(ds), i);
}

static void lazyseq_tostring(void *p, BenderBuffer *buffer) {
    BenderLazySeq *ls = (BenderLazySeq *) p;
    char text[64];
    snprintf(text, sizeof(text), "%d realized%s", (int) ls->count, ls->done ? ", done" : "");
    bender_buffer_push_cstring(buffer, text);
}

const BenderAbstractType bender_lazyseq_type = {
    "core/lazy-seq",
    lazyseq_gc,
    lazyseq_gcmark,
    lazyseq_get,
    lazyseq_put,
    NULL, /* marshal: closures do not survive an image */
    NULL,
    lazyseq_tostring,
    NULL, /* compare */
    NULL, /* hash */
    lazyseq_next,
    BENDER_ATEND_NEXT
};

static BenderLazySeq *lazyseq_arg(const Bender *argv, int32_t n) {
    return (BenderLazySeq *) bender_getabstract(argv, n, &bender_lazyseq_type);
}

BENDER_CORE_FN(cfun_lazyseq_new,
              "(lazy-seq/new step)",
              "Creates a cached lazy sequence. `step` is called as `(step seq)` "
              "each time the next element is needed and returns that element, "
              "`seq` itself to end the sequence, or `(lazy-seq/splice seq tail)` "
              "to continue as the elements of lazy sequence `tail`. Each element "
              "is computed once. Most code should use the `lazy-seq` macro or "
              "`iterate` instead."
             ) {
    bender_fixarity(argc, 1);
    BenderFunction *step = bender_getfunction(argv, 0);
    BenderLazySeq *ls = (BenderLazySeq *) bender_abstract(&bender_lazyseq_type, sizeof(BenderLazySeq));
    ls->step = step;
    ls->items = NULL;
    ls->fwd = NULL;
    ls->pending = NULL;
    ls->owner = NULL;
    ls->owner_frame = 0;
    ls->off = 0;
    ls->count = 0;
    ls->cap = 0;
    ls->busy = 0;
    ls->done = 0;
    return bender_wrap_abstract(ls);
}

BENDER_CORE_FN(cfun_lazyseq_splice,
              "(lazy-seq/splice seq tail)",
              "Only for use as the return value of `seq`'s own step: makes `seq` "
              "continue as all the elements of lazy sequence `tail`, without "
              "nesting one sequence inside another.") {
    bender_fixarity(argc, 2);
    BenderLazySeq *ls = lazyseq_arg(argv, 0);
    (void) lazyseq_arg(argv, 1);
    if (!ls->busy || ls->owner != bender_vm.fiber)
        bender_panic("lazy-seq/splice is only allowed inside the sequence's own step");
    ls->pending = (BenderLazySeq *) bender_unwrap_abstract(argv[1]);
    return argv[1];
}

BENDER_CORE_FN(cfun_lazyseq_realized,
              "(lazy-seq/realized seq)",
              "Returns the number of elements of `seq` computed so far, without "
              "computing any more.") {
    bender_fixarity(argc, 1);
    return bender_wrap_integer(lazyseq_arg(argv, 0)->count);
}

BENDER_CORE_FN(cfun_lazyseq_done_p,
              "(lazy-seq/done? seq)",
              "Returns true once `seq` is known to have ended (its end has been reached "
              "by some traversal).") {
    bender_fixarity(argc, 1);
    return bender_wrap_boolean(lazyseq_arg(argv, 0)->done);
}

void bender_lib_lazyseq_pull(BenderTable *env);

void bender_lib_lazyseq(BenderTable *env) {
    BenderRegExt cfuns[] = {
        BENDER_CORE_REG("lazy-seq/new", cfun_lazyseq_new),
        BENDER_CORE_REG("lazy-seq/splice", cfun_lazyseq_splice),
        BENDER_CORE_REG("lazy-seq/realized", cfun_lazyseq_realized),
        BENDER_CORE_REG("lazy-seq/done?", cfun_lazyseq_done_p),
        BENDER_REG_END
    };
    bender_core_cfuns_ext(env, NULL, cfuns);
    bender_lib_lazyseq_pull(env);
}

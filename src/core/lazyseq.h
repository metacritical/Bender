/* AI-authored: the core/lazy-seq abstract type (lazyseq.c) and the hooks
 * the interpreter uses to realize lazy-seq elements without C recursion
 * (lazyseq_pull.c, vm_lazy.h). See docs/clojure-style.md.
 * SPDX-License-Identifier: MIT */

#ifndef BENDER_LAZYSEQ_H
#define BENDER_LAZYSEQ_H

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#endif

typedef struct BenderLazySeq {
    BenderFunction *step;          /* NULL once ended or spliced */
    Bender *items;                 /* realized elements */
    struct BenderLazySeq *fwd;     /* splice target, or NULL */
    struct BenderLazySeq *pending; /* splice requested by the running step */
    BenderFiber *owner;            /* fiber running the step, while busy */
    int32_t owner_frame;           /* that fiber's frame of lazy-seq/pull */
    int32_t off;                   /* own index i >= count reads fwd index i + off */
    int32_t count;
    int32_t cap;
    int busy;                      /* a step call is in progress */
    int done;                      /* the sequence has ended */
} BenderLazySeq;

extern const BenderAbstractType bender_lazyseq_type;

/* Modes of a realization request: what the interrupted instruction wants. */
#define BENDER_LAZY_NEXT 0
#define BENDER_LAZY_GET 1
#define BENDER_LAZY_IN 2

/* lazyseq.c: the cache. Realize what can be realized without running a
 * step; return the seq whose step must run next, or NULL once position
 * `upto` exists or the sequence has ended. Raises on a splice cycle. */
BenderLazySeq *bender_lazyseq_fill_nostep(BenderLazySeq *ls, int32_t upto);
/* The position a request needs realized, or -1 for none. */
int32_t bender_lazyseq_want(Bender key, int mode);
/* Store a step result for `t` (an element, `t` itself to end, or a splice). */
void bender_lazyseq_store(BenderLazySeq *t, Bender out);

/* lazyseq_pull.c: the puller, a small bytecode function
 * `(lazy-seq/pull seq key mode t step)` that calls t's step as an ordinary
 * call on the current fiber, stores the result, and answers the request. */
BenderFunction *bender_lazyseq_puller(void);
extern const int bender_lazyseq_store_mark;
Bender bender_lazyseq_store_key(void);
/* Raise if `t` is busy with a live step; clear a stale busy mark. */
void bender_lazyseq_check_free(BenderLazySeq *t);
/* Mark `t` busy for the puller frame `frame` of `owner` (-1: from C). */
void bender_lazyseq_begin(BenderLazySeq *t, BenderFiber *owner, int32_t frame);
/* The puller's store: returns 0 unless `key` is the private store key. */
int bender_lazyseq_put_store(BenderLazySeq *t, Bender key, Bender value);
/* Realize from C (an abstract get/next reached from a cfunction): calls
 * the puller with bender_call. */
void bender_lazyseq_realize_c(BenderLazySeq *ls, int32_t upto);

/* Interpreter hooks. JOP_NEXT gets a BENDER_POINTER sentinel from
 * bender_next_impl when the next position needs a step; JOP_GET, JOP_IN,
 * JOP_GET_INDEX and JOP_IN_IMMEDIATE ask bender_lazyseq_vm_target. In both
 * cases the VM turns the instruction into a call of the puller. */
Bender bender_lazyseq_next_vm(void *abst, Bender key);
/* The seq whose step must run before abstract `ds` can answer, or NULL
 * (not a lazy seq, or nothing to run). */
BenderLazySeq *bender_lazyseq_vm_target(Bender ds, Bender key, int mode);
/* If abstract `ds` needs a step to answer (mode, key) and no call is being
 * built, push the puller's five arguments and return 1 (run_vm then enters
 * the puller); else 0. Raises if the seq to step is busy. */
int bender_lazyseq_vm_push(BenderFiber *fiber, Bender ds, Bender key, int mode);
/* After the puller's frame is pushed: mark its seq busy for that frame. */
void bender_lazyseq_begin_frame(BenderFiber *fiber);
extern const int bender_lazyseq_pending_mark;
/* The pending sentinel is one fixed pointer value: a pointer-typed key (a
 * table keyed by raw pointers, as the profiler's is) never matches it. */
#define bender_lazyseq_sentinel_p(x) (bender_checktype((x), BENDER_POINTER) && \
    bender_unwrap_pointer(x) == (void *) &bender_lazyseq_pending_mark)

#endif

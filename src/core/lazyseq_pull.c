/* AI-authored: realizing lazy-seq elements (lazyseq.c, docs/clojure-style.md).
 *
 * When the interpreter meets an element that needs a step (JOP_NEXT,
 * JOP_GET, JOP_IN and their index forms; vm_lazy.h) it finds the seq `t`
 * whose step must run (the seq itself, or the frontier of its splice chain),
 * marks it busy, and calls the puller in place of the instruction, exactly
 * like a JOP_CALL whose result lands in the instruction's destination:
 *
 *   (fn lazy-seq/pull [seq key mode t step]
 *     (put t <store key> (step t))
 *     (case mode 0 (next seq key) 1 (get seq key) (in seq key)))
 *
 * The put stores the step's result into `t` (an element, the end, or a
 * splice) and frees it. The request is then answered by the instruction that
 * was interrupted; if that position needs yet another step (a splice chain),
 * the instruction enters the puller again.
 *
 * The step is therefore an ordinary call on the demanding fiber: it sees the
 * caller's dynamic bindings, the GC may collect while it runs, it can be
 * preempted by the ev scheduler or yield like any other code, and a step that
 * pulls from another lazy seq nests interpreter frames rather than C frames,
 * so a chain of thousands of nested seqs (a lazy sieve, 5000 nested maps)
 * needs no C recursion. Access from C (a cfunction calling bender_get or
 * bender_next) calls the puller with bender_call, one C level per C entry.
 *
 * A seq whose step is running is busy, owned by the fiber and the puller
 * frame that started it. Demanding a busy seq raises, unless the owner has
 * finished (an error unwound it: the seq is then reusable, so an error never
 * poisons a seq) or no longer has that frame. The store key is a private
 * pointer value no Bender code can construct.
 * SPDX-License-Identifier: MIT */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "fiber.h"
#include "util.h"
#include "lazyseq.h"
#endif

#include <string.h>

#define LZ_SS(op, a, b) ((uint32_t)(op) | ((uint32_t)(a) << 8) | ((uint32_t)(b) << 16))
#define LZ_SSS(op, a, b, c) (LZ_SS(op, a, b) | ((uint32_t)(c) << 24))
#define LZ_S(op, a) ((uint32_t)(op) | ((uint32_t)(a) << 8))
#define LZ_SI(op, a, i) ((uint32_t)(op) | ((uint32_t)(a) << 8) | ((uint32_t)(i) << 16))

const int bender_lazyseq_store_mark = 0;

Bender bender_lazyseq_store_key(void) {
    return bender_wrap_pointer((void *) &bender_lazyseq_store_mark);
}

BenderFunction *bender_lazyseq_puller(void) {
    /* slots: 0 seq, 1 key, 2 mode, 3 t, 4 step, 5 scratch, 6 store key */
    static const uint32_t code[] = {
        LZ_S(JOP_PUSH, 3),
        LZ_SS(JOP_CALL, 5, 4),                 /* v = (step t) */
        LZ_SI(JOP_LOAD_CONSTANT, 6, 0),
        LZ_SSS(JOP_PUT, 3, 6, 5),              /* (put t <store key> v) */
        LZ_SSS(JOP_EQUALS_IMMEDIATE, 5, 2, 0), /* answer the request */
        LZ_SI(JOP_JUMP_IF_NOT, 5, 3),
        LZ_SSS(JOP_NEXT, 5, 0, 1),
        LZ_S(JOP_RETURN, 5),
        LZ_SSS(JOP_EQUALS_IMMEDIATE, 5, 2, 1),
        LZ_SI(JOP_JUMP_IF_NOT, 5, 3),
        LZ_SSS(JOP_GET, 5, 0, 1),
        LZ_S(JOP_RETURN, 5),
        LZ_SSS(JOP_IN, 5, 0, 1),
        LZ_S(JOP_RETURN, 5)
    };
    if (bender_vm.lazyseq_puller) return bender_vm.lazyseq_puller;
    BenderFuncDef *def = bender_funcdef_alloc();
    def->arity = 5;
    def->min_arity = 5;
    def->max_arity = 5;
    def->slotcount = 7;
    def->name = bender_cstring("lazy-seq/pull");
    def->source = bender_cstring("src/core/lazyseq_pull.c");
    def->bytecode = bender_malloc(sizeof(code));
    def->constants = bender_malloc(sizeof(Bender));
    if (!def->bytecode || !def->constants) {
        BENDER_OUT_OF_MEMORY;
    }
    memcpy(def->bytecode, code, sizeof(code));
    def->bytecode_length = (int32_t)(sizeof(code) / sizeof(uint32_t));
    def->constants[0] = bender_lazyseq_store_key();
    def->constants_length = 1;
    bender_def_addflags(def);
    bender_vm.lazyseq_puller = bender_thunk(def);
    bender_gcroot(bender_wrap_function(bender_vm.lazyseq_puller));
    return bender_vm.lazyseq_puller;
}

/* Is `t`'s running step still live? A finished owner fiber, or an owner
 * that no longer has the puller frame that started the step, means the step
 * was unwound by an error and the seq may be stepped again. A step entered
 * from C (owner_frame < 0) is live while its fiber is. */
static int lazyseq_busy_live(BenderLazySeq *t) {
    BenderFiber *f = t->owner;
    BenderFiberStatus s;
    if (NULL == f) return 0;
    s = bender_fiber_status(f);
    if (s == BENDER_STATUS_DEAD || s == BENDER_STATUS_ERROR ||
            (s >= BENDER_STATUS_USER0 && s <= BENDER_STATUS_USER4)) return 0;
    if (f != bender_vm.fiber || t->owner_frame < 0) return 1;
    for (int32_t fr = f->frame; fr > 0; fr = bender_stack_frame(f->data + fr)->prevframe) {
        if (fr == t->owner_frame)
            return bender_stack_frame(f->data + fr)->func == bender_vm.lazyseq_puller;
        if (fr < t->owner_frame) break;
    }
    return 0;
}

void bender_lazyseq_check_free(BenderLazySeq *t) {
    if (!t->busy) return;
    if (lazyseq_busy_live(t)) {
        if (t->owner == bender_vm.fiber)
            bender_panic("lazy-seq re-entered while it was being realized");
        bender_panic("lazy-seq is being realized by another fiber that is suspended in its step: "
                     "resume that fiber to finish it, or call (lazy-seq/release seq) to abandon "
                     "that step so the next demand runs it again");
    }
    t->busy = 0;
    t->owner = NULL;
    t->pending = NULL;
}

void bender_lazyseq_begin(BenderLazySeq *t, BenderFiber *owner, int32_t frame) {
    t->busy = 1;
    t->owner = owner;
    t->owner_frame = frame;
    t->pending = NULL;
}

int bender_lazyseq_put_store(BenderLazySeq *t, Bender key, Bender value) {
    if (!bender_checktype(key, BENDER_POINTER) ||
            bender_unwrap_pointer(key) != (void *) &bender_lazyseq_store_mark) return 0;
    if (!t->busy || t->owner != bender_vm.fiber)
        bender_panic("lazy-seq/pull: the sequence is not being realized here");
    t->busy = 0;
    t->owner = NULL;
    bender_lazyseq_store(t, value);
    return 1;
}

/* Out of line and cold so run_vm's hot paths stay as they were. */
#if defined(__GNUC__) || defined(__clang__)
__attribute__((cold, noinline))
#elif defined(_MSC_VER)
__declspec(noinline)
#endif
int bender_lazyseq_vm_push(BenderFiber *fiber, Bender ds, Bender key, int mode) {
    BenderLazySeq *t;
    if (fiber->stacktop != fiber->stackstart) return 0;
    t = bender_lazyseq_vm_target(ds, key, mode);
    if (NULL == t) return 0;
    bender_lazyseq_check_free(t);
    bender_fiber_push3(fiber, ds, key, bender_wrap_integer(mode));
    bender_fiber_push2(fiber, bender_wrap_abstract(t), bender_wrap_function(t->step));
    return 1;
}

void bender_lazyseq_begin_frame(BenderFiber *fiber) {
    Bender t = fiber->data[fiber->frame + 3];
    bender_lazyseq_begin((BenderLazySeq *) bender_unwrap_abstract(t), fiber, fiber->frame);
}

void bender_lazyseq_realize_c(BenderLazySeq *ls, int32_t upto) {
    BenderLazySeq *t = bender_lazyseq_fill_nostep(ls, upto);
    Bender args[5];
    if (NULL == t) return;
    bender_lazyseq_check_free(t);
    args[0] = bender_wrap_abstract(ls);
    args[1] = bender_wrap_integer(upto);
    args[2] = bender_wrap_integer(BENDER_LAZY_GET);
    args[3] = bender_wrap_abstract(t);
    args[4] = bender_wrap_function(t->step);
    bender_lazyseq_begin(t, bender_vm.fiber, -1);
    (void) bender_call(bender_lazyseq_puller(), 5, args);
}

BENDER_CORE_FN(cfun_lazyseq_release,
              "(lazy-seq/release seq)",
              "Abandon a step of `seq` left suspended in another fiber (for example a "
              "coroutine that yielded inside the step and was never resumed), so the "
              "next demand runs the step again. If that fiber is resumed later, its "
              "step's result is refused with an error. Returns true if a step was "
              "abandoned. Raises if the step is running in the current fiber.") {
    bender_fixarity(argc, 1);
    BenderLazySeq *t = (BenderLazySeq *) bender_getabstract(argv, 0, &bender_lazyseq_type);
    if (!t->busy) return bender_wrap_false();
    if (lazyseq_busy_live(t) && t->owner == bender_vm.fiber)
        bender_panic("lazy-seq/release: the step is running in this fiber");
    t->busy = 0;
    t->owner = NULL;
    t->pending = NULL;
    return bender_wrap_true();
}

void bender_lib_lazyseq_pull(BenderTable *env) {
    BenderRegExt cfuns[] = {
        BENDER_CORE_REG("lazy-seq/release", cfun_lazyseq_release),
        BENDER_REG_END
    };
    bender_core_cfuns_ext(env, NULL, cfuns);
}

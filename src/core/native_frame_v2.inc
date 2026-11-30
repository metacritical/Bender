/* AI-authored frame identity transactions. Included after recovery storage. */
#ifdef BENDER_NATIVE_EXECUTORS
#ifndef BENDER_AMALG
#include "fiber.h"
#endif
uint64_t bender_native_frame_v2_lookup(BenderFiber *f, int32_t offset) {
    NV2Fiber *e = nv2_fiber(f, 0);
    NV2Frame *p;
    for (p = e ? e->frames : NULL; p; p = p->next)
        if (p->offset == offset) return p->serial;
    return 0;
}
/* No sidecar is changed until every fallible operation has succeeded.
 * Pop frees nodes so the global fast-path flag returns to zero at quiescence. */
void bender_native_frame_v2_push(BenderFiber *f, int32_t offset) {
    NV2Fiber *e = nv2_fiber(f, 0);
    NV2Frame *p = NULL;
    uint64_t serial;
#ifdef BENDER_NATIVE_FRAME_MUTATE_EARLY
    f->stacktop++;
#endif
    if (!p) p = nv2_allocate(sizeof(*p));
    if (!p) {
#ifdef BENDER_NATIVE_FRAME_MUTATE_ABORT
        abort();
#endif
        bender_panic("native v2 frame identity allocation exhausted");
    }
    serial = nv2_issue();
    if (!serial || !nv2_reserve_recovery(f)) {
        free(p);
        bender_panic("native v2 frame identity resources exhausted");
    }
    e = nv2_fiber(f, 0);
    p->offset = offset;
#ifdef BENDER_NATIVE_FRAME_MUTATE_REUSE
    p->serial = 1;
#else
    p->serial = serial;
#endif
    p->next = e->frames; e->frames = p;
    nv2_count_add(&nv2_frame_total);
}
/* Cold enabled route keeps all vararg staging/register pressure out of the
 * ordinary no-attachment funcframe path. No fallible work follows push. */
int bender_native_frame_v2_funcframe(BenderFiber *f, BenderFunction *fn) {
    BenderFuncDef *d = fn->def;
    int32_t argc = f->stacktop - f->stackstart;
    int32_t offset = f->stackstart, oldframe = f->frame;
    int32_t top = offset + d->slotcount + BENDER_FRAME_SIZE;
    Bender vararg = bender_wrap_nil();
    if (argc < d->min_arity || argc > d->max_arity) return 1;
    if (f->capacity < top) bender_fiber_setcapacity(f, 2 * top);
#ifdef BENDER_DEBUG
    else bender_fiber_refresh_memory(f);
#endif
    if (d->flags & BENDER_FUNCDEF_FLAG_VARARG) {
        int32_t h = offset + d->arity;
        int32_t n = f->stacktop > h ? f->stacktop - h : 0;
        const Bender *a = n ? f->data + h : NULL;
        if (d->flags & BENDER_FUNCDEF_FLAG_STRUCTARG) {
            BenderKV *st = bender_struct_begin(n & ~1);
            for (int32_t i = 0; i + 1 < n; i += 2)
                bender_struct_put(st, a[i], a[i + 1]);
            vararg = bender_wrap_struct(bender_struct_end(st));
        } else vararg = bender_wrap_tuple(bender_tuple_n(a, n));
    }
    bender_native_frame_v2_push(f, offset);
    for (int32_t i = f->stacktop; i < top; i++) f->data[i] = bender_wrap_nil();
    f->frame = offset; f->stacktop = f->stackstart = top;
    BenderStackFrame *frame = bender_fiber_frame(f);
    frame->prevframe = oldframe; frame->pc = d->bytecode;
    frame->func = fn; frame->env = NULL; frame->flags = 0;
    if (d->flags & BENDER_FUNCDEF_FLAG_VARARG) f->data[offset + d->arity] = vararg;
    return 0;
}
void bender_native_frame_v2_pop(BenderFiber *f) {
    NV2Fiber *e = nv2_fiber(f, 0);
    NV2Frame **p, *old;
    if (!e) return;
    p = &e->frames;
    while (*p && (*p)->offset != f->frame) p = &(*p)->next;
    if (!*p) return; /* pre-existing or not-yet-supported frame seam */
    old = *p; *p = old->next;
    free(old);
    nv2_count_sub(&nv2_frame_total);
}
#endif

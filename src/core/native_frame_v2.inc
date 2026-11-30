/* AI-authored frame identity transactions. Included after recovery storage. */
#ifdef BENDER_NATIVE_EXECUTORS
#ifndef BENDER_AMALG
#include "fiber.h"
#endif
/* Reserve before destruction. The recovery list also owns reservations across
 * callback longjmps; nested callbacks can create independent transactions. */
void bender_native_frame_v2_reset_begin(BenderFiber *f) {
    NV2Recovery *r = nv2_recovery(0), *fresh = NULL;
    NV2Reset *p = nv2_allocate(sizeof(*p));
    NV2Fiber *e = nv2_allocate(sizeof(*e));
    NV2Frame *frame = nv2_allocate(sizeof(*frame));
    uint64_t identity = nv2_issue(), serial = nv2_issue();
    if (!r) r = fresh = nv2_allocate(sizeof(*r));
    if (!p || !e || !frame || !r || !identity || !serial) {
        free(p); free(e); free(frame); free(fresh);
#ifdef BENDER_NATIVE_RESET_MUTATE_ABORT
        abort();
#endif
        bender_panic("native v2 reset identity resources exhausted");
    }
    e->fiber = f; e->identity = identity; e->frames = frame;
    frame->serial = serial;
    nv2_count_add(&nv2_frame_total);
    p->fiber = f; p->replacement = e; p->entering = 1;
    p->destination = (void *)bender_vm.signal_buf;
    p->next = r->resets; r->resets = p;
    if (fresh) bender_vm.native_v2_recovery = fresh;
}
int bender_native_frame_v2_reset_pending(BenderFiber *f) {
    NV2Recovery *r = nv2_recovery(0);
    if (r && r->resets && r->resets->fiber == f && r->resets->entering == 1) {
        r->resets->entering = 0;
        return 1;
    }
    return 0;
}
void bender_native_frame_v2_reset_end(BenderFiber *f, int ok) {
    NV2Recovery *r = nv2_recovery(0);
    NV2Reset *p;
    if (!r || !r->resets || r->resets->fiber != f || r->resets->entering == 2) return;
    p = r->resets; r->resets = p->next;
    if (!ok) { nv2_reset_free(p); return; }
    /* Callbacks may have reset or pushed on this same fiber. Replace their
     * sidecar in place: there must never be two entries for one fiber. This
     * retires identities only, not callback-created native authority. */
    NV2Fiber **slot = &r->buckets[nv2_bucket(f)];
#ifndef BENDER_NATIVE_RESET_MUTATE_DUPLICATE
    while (*slot && (*slot)->fiber != f) slot = &(*slot)->next;
    if (*slot) {
        NV2Fiber *old = *slot;
        p->replacement->next = old->next;
        p->replacement->parked = old->parked;
        nv2_frames_free(old->frames);
        free(old);
    }
#else
    p->replacement->next = *slot;
#endif
    p->replacement->frames->offset = f->frame;
    *slot = p->replacement;
    free(p);
}
/* AI-authored tail reservation shares reset's unwind-owned plain storage. */
void *bender_native_frame_v2_tail_begin(BenderFiber *f) {
    bender_native_frame_v2_reset_begin(f);
    nv2_recovery(0)->resets->entering = 2;
    return nv2_recovery(0)->resets;
}
void bender_native_frame_v2_tail_end(BenderFiber *f, void *reservation) {
    NV2Recovery *r = nv2_recovery(0);
    NV2Reset *p;
    NV2Fiber **slot, *e;
    NV2Frame **fp, *old, *frame;
#ifdef BENDER_NATIVE_TAIL_MUTATE_LATE
    reservation = bender_native_frame_v2_tail_begin(f);
    r = nv2_recovery(0);
#endif
    if (!reservation) {
        bender_native_frame_v2_pop(f);
        return;
    }
    p = r->resets; r->resets = p->next;
#if defined(BENDER_NATIVE_FRAME_MUTATE_TAIL) || defined(BENDER_NATIVE_TAIL_MUTATE_SKIP)
    nv2_reset_free(p); bender_native_frame_v2_pop(f); return;
#endif
    slot = &r->buckets[nv2_bucket(f)];
    while (*slot && (*slot)->fiber != f) slot = &(*slot)->next;
    e = *slot;
#ifdef BENDER_NATIVE_TAIL_MUTATE_DUPLICATE
    p->replacement->next = e; *slot = p->replacement;
    p->replacement->frames->offset = f->frame;
    free(p); return;
#endif
    frame = p->replacement->frames;
    if (!e) {
        e = p->replacement;
        e->frames = NULL;
        *slot = e;
    } else free(p->replacement);
    /* A callback may replace the sidecar: find it again, never cache it. */
    fp = &e->frames;
    while (*fp && (*fp)->offset != f->frame) fp = &(*fp)->next;
    if (*fp) {
        old = *fp; *fp = old->next;
        free(old); nv2_count_sub(&nv2_frame_total);
    }
    frame->offset = f->frame;
    frame->next = e->frames; e->frames = frame;
    free(p);
}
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

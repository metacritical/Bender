/* AI-authored private recovery state. Included by native_activation_v2.c. */
#ifdef BENDER_NATIVE_EXECUTORS
size_t nv2_frame_total;
typedef struct NV2Frame { struct NV2Frame *next; int32_t offset; uint64_t serial; } NV2Frame;
static void nv2_frames_free(NV2Frame *p) {
    while (p) { NV2Frame *next = p->next; free(p); nv2_count_sub(&nv2_frame_total); p = next; }
}
typedef struct NV2Fiber NV2Fiber;
typedef struct NV2Try NV2Try;
/* Pending resets own only plain C storage; never GC values or callback inputs. */
typedef struct NV2Reset {
    struct NV2Reset *next;
    NV2Fiber *replacement;
    BenderFiber *fiber;
    void *destination;
    int entering;
} NV2Reset;
struct NV2Fiber {
    NV2Fiber *next;
    BenderFiber *fiber;
    uint64_t identity;
    BenderNativeActivationV2 *parked;
    NV2Frame *frames;
};
static void nv2_reset_free(NV2Reset *p) {
    nv2_frames_free(p->replacement->frames);
    free(p->replacement);
    free(p);
}
struct NV2Try {
    NV2Try *next;
    BenderTryState *state;
    BenderFiber *fiber;
    uint64_t incarnation;
    uint64_t *watermark;
    size_t count;
};
typedef struct {
    NV2Fiber *buckets[64];
    NV2Try *tries;
    NV2Reset *resets;
    BenderNativeActivationV2 *host;
} NV2Recovery;
static NV2Recovery *nv2_recovery(int create) {
    NV2Recovery *r = bender_vm.native_v2_recovery;
    if (!r && create) {
        r = calloc(1, sizeof(*r));
        if (!r) nv2_fatal();
        bender_vm.native_v2_recovery = r;
    }
    return r;
}
static unsigned nv2_bucket(BenderFiber *f) {
    return (unsigned)(((uintptr_t)f >> 4) & 63);
}
static NV2Fiber *nv2_fiber(BenderFiber *f, int create) {
    NV2Recovery *r = nv2_recovery(create);
    NV2Fiber *e;
    if (!r) return NULL;
    for (e = r->buckets[nv2_bucket(f)]; e; e = e->next)
        if (e->fiber == f) return e;
    if (!create) return NULL;
    e = calloc(1, sizeof(*e));
    if (!e) nv2_fatal();
    e->fiber = f; e->identity = nv2_issue();
    if (!e->identity) nv2_fatal();
    e->next = r->buckets[nv2_bucket(f)];
    r->buckets[nv2_bucket(f)] = e;
    return e;
}
static uint64_t nv2_fiber_lookup(BenderFiber *f) {
    NV2Fiber *e = nv2_fiber(f, 0);
    return e ? e->identity : 0;
}
/* Fallible cold reservation; publish no lookup node until all resources exist. */
static int nv2_reserve_recovery(BenderFiber *f) {
    NV2Recovery *r = nv2_recovery(0), *fresh = NULL;
    NV2Fiber *e = NULL;
    if (r && (!f || nv2_fiber(f, 0))) return 1;
    if (!r) {
        fresh = nv2_allocate(sizeof(*fresh));
        if (!fresh) return 0;
        r = fresh;
    }
    if (f) {
        e = nv2_allocate(sizeof(*e));
        if (!e) { free(fresh); return 0; }
        e->fiber = f; e->identity = nv2_issue();
        if (!e->identity) { free(e); free(fresh); return 0; }
        e->next = r->buckets[nv2_bucket(f)];
        r->buckets[nv2_bucket(f)] = e;
    }
    if (fresh) bender_vm.native_v2_recovery = fresh;
    return 1;
}
uint64_t bender_native_activation_v2_fiber_id(BenderFiber *f) {
    return nv2_fiber(f, 1)->identity;
}
void bender_native_activation_v2_try(BenderTryState *s, int restore) {
    NV2Recovery *r;
    NV2Try **p, *t;
    /* A try entered without native authority has an implicit empty watermark.
     * This also covers outer C frames predating the first v2 activation. */
    if (!restore && !nv2_top) return;
    r = nv2_recovery(!restore);
    if (!r) return;
    p = &r->tries;
    while (*p && (*p)->state != s) p = &(*p)->next;
    if (restore) {
        NV2Try *top = r->tries;
        while (top && top->fiber != bender_vm.fiber) top = top->next;
        if (!*p) return; /* An implicit empty checkpoint. */
        if (top != *p) nv2_fatal();
        t = *p;
        /* Never restore an activation pointer from the checkpoint. Unwind
         * already discarded dying frames; live suspended authority stays so. */
        *p = t->next; free(t->watermark); free(t);
    } else {
        if (*p) nv2_fatal();
        t = calloc(1, sizeof(*t));
        if (!t) nv2_fatal();
        t->state = s; t->fiber = bender_vm.fiber;
        t->incarnation = nv2_issue();
        if (!t->incarnation) nv2_fatal();
        {
            BenderNativeActivationV2 *a;
            size_t n = 0;
            for (a = nv2_top; a; a = a->previous) t->count++;
            if (t->count) {
                t->watermark = malloc(t->count * sizeof(uint64_t));
                if (!t->watermark) nv2_fatal();
                for (a = nv2_top; a; a = a->previous) t->watermark[n++] = a->activation;
            }
        }
        t->next = r->tries; r->tries = t;
    }
}
void bender_native_activation_v2_unwind(void) {
    NV2Recovery *r = nv2_recovery(0);
    NV2Try *t;
    uint64_t boundary = 0;
    if (r) {
        NV2Reset **rp = &r->resets;
        while (*rp) {
            NV2Reset *pending = *rp;
            if (pending->destination == (void *)bender_vm.signal_buf) {
                *rp = pending->next;
#ifndef BENDER_NATIVE_RESET_MUTATE_LEAK
#ifdef BENDER_NATIVE_TAIL_MUTATE_LEAK
                if (pending->entering != 2)
#endif
                nv2_reset_free(pending);
#endif
            } else rp = &pending->next;
        }
        for (t = r->tries; t; t = t->next)
            if (&t->state->buf == bender_vm.signal_buf) {
                {
                    size_t n;
                    BenderNativeActivationV2 *a;
                    for (n = 0; n < t->count && !boundary; n++)
                        for (a = nv2_top; a; a = a->previous)
                            if (a->activation == t->watermark[n]) { boundary = a->activation; break; }
                }
                /* Remove only dead try frames on this running stack. */
                {
                    NV2Try **p = &r->tries;
                    while (*p != t) {
                        NV2Try *dead = *p;
                        if (dead->fiber == t->fiber) { *p = dead->next; free(dead->watermark); free(dead); }
                        else p = &dead->next;
                    }
                }
                break;
            }
        if (!t) {
            /* The destination predates native authority: all checkpoints on
             * this fiber's unwound C stack are dead. */
            NV2Try **p = &r->tries;
            while (*p) {
                NV2Try *dead = *p;
                if (dead->fiber == bender_vm.fiber) {
                    *p = dead->next; free(dead->watermark); free(dead);
                } else p = &dead->next;
            }
        }
    }
    while ((nv2_top ? nv2_top->activation : 0) != boundary) {
        if (!nv2_top) nv2_fatal();
        bender_native_activation_v2_abandon(nv2_top);
    }
}
void bender_native_activation_v2_await(void) {
    BenderNativeActivationV2 *a;
    for (a = nv2_top; a; a = a->previous)
        if (a->running && a->phase != NV2_SUSPENDED) nv2_fatal();
}
void bender_native_activation_v2_switch(BenderFiber *f, int load) {
    NV2Recovery *r = nv2_recovery(0);
    NV2Fiber *e = nv2_fiber(f, 0);
    BenderNativeActivationV2 **slot;
    if (!r) return;
    /* Register parking alone never allocates a fiber identity. */
    if (f && !e) {
        if (!load && nv2_top) nv2_fatal();
        return;
    }
    slot = f ? &e->parked : &r->host;
    if (load) {
        if (nv2_top) nv2_fatal();
        if (*slot) { bender_native_activation_v2_unpark(*slot); *slot = NULL; }
    } else {
        if (*slot) nv2_fatal();
        if (nv2_top) {
            *slot = nv2_top;
            bender_native_activation_v2_park();
        }
    }
}
void bender_native_activation_v2_fiber_clear(BenderFiber *f) {
    NV2Recovery *r = nv2_recovery(0);
    NV2Fiber **p, *e;
    NV2Try **tp;
    BenderNativeActivationV2 *a;
    if (!r) return;
    /* Registry insertion order is inner-first, so descendants die first. */
    for (;;) {
        for (a = bender_vm.native_v2_activations; a; a = a->registry_next)
            if (a->origin.fiber == f) break;
        if (!a) break;
        bender_native_activation_v2_abandon(a);
    }
    tp = &r->tries;
    while (*tp) {
        NV2Try *t = *tp;
        if (t->fiber == f) { *tp = t->next; free(t->watermark); free(t); }
        else tp = &t->next;
    }
    p = &r->buckets[nv2_bucket(f)];
    while (*p && (*p)->fiber != f) p = &(*p)->next;
    if (*p) { e = *p; *p = e->next; nv2_frames_free(e->frames); free(e); }
    /* A duplicate would leave stale identities reachable after reset/free. */
    for (e = r->buckets[nv2_bucket(f)]; e; e = e->next)
        if (e->fiber == f) nv2_fatal();
}
static void nv2_recovery_abandon(BenderNativeActivationV2 *a) {
    NV2Recovery *r = nv2_recovery(0);
    unsigned n;
    if (!r) return;
    if (r->host == a) r->host = a->previous;
    for (n = 0; n < 64; n++) {
        NV2Fiber *f;
        for (f = r->buckets[n]; f; f = f->next)
            if (f->parked == a) f->parked = a->previous;
    }
}
static void nv2_recovery_free(void) {
    NV2Recovery *r = nv2_recovery(0);
    unsigned i;
    if (!r) return;
    /* Only actual native authority prevents teardown. Checkpoints and
     * identities can belong to C frames still on the stack during os/exit. */
    if (r->host) nv2_fatal();
    for (i = 0; i < 64; i++) {
        NV2Fiber *e = r->buckets[i];
        while (e) {
            NV2Fiber *next = e->next;
            if (e->parked) nv2_fatal();
            nv2_frames_free(e->frames);
            free(e); e = next;
        }
    }
    while (r->tries) {
        NV2Try *t = r->tries;
        r->tries = t->next; free(t->watermark); free(t);
    }
    while (r->resets) {
        NV2Reset *p = r->resets;
        r->resets = p->next; nv2_reset_free(p);
    }
    free(r); bender_vm.native_v2_recovery = NULL;
}
#endif

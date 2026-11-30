/* AI-authored debug-only recorder, completeness oracle and reporting census.
 * Sessions own raw storage per VM; replay observes dispatch-time values, never
 * calls callbacks or marks. Callers must replay before sweep and end before
 * object reuse. Destructive callback mutation is unsupported. */
#ifndef BENDER_GC_NURSERY_H
#define BENDER_GC_NURSERY_H
#ifndef BENDER_NURSERY_COUNT
#define BENDER_NURSERY_COUNT 0
#endif
#if BENDER_NURSERY_COUNT
#ifdef NDEBUG
#error BENDER_NURSERY_COUNT requires a debug build
#endif
#define BENDER_NURSERY_FIELD void *nursery_record; uint64_t nursery_collection; int nursery_weak_hazard;
#define BN_WEAK_BIRTH(t) do { if ((t) >= BENDER_MEMORY_TABLE_WEAKK) bender_vm.nursery_weak_hazard = 1; } while (0)
void bender_nursery_stamp(void *head);
#define BN_STAMP(h) bender_nursery_stamp(h)
/* Exactly when the oracle suppresses the production minor pruning gate. */
#define BN_FULL_TRACING_ACTIVE() \
    (bender_vm.nursery_record && BENDER_GC_SCOPED_NARROW != bender_gc_scoped_mode())
typedef enum { BN_VALUE, BN_FUNCDEF, BN_SHALLOW } BenderNurseryEdgeKind;
typedef struct { BenderNurseryEdgeKind kind; Bender value; void *raw; } BenderNurseryEdge;
typedef void (*BenderNurseryEmit)(const BenderNurseryEdge *, void *);
typedef struct {
    size_t bytes, peak, cap, dispatches, edges, dispatch_capacity, edge_capacity;
    size_t dispatch_size, edge_size, shallow_holders;
    int incomplete;
#if BENDER_NURSERY_PAGES
    int clean;
#endif
} BenderNurseryStats;
void bender_nursery_begin(void);
void bender_nursery_verify(BenderFiber *target, int scope);
void bender_nursery_ev_roots(BenderNurseryEmit emit, void *ctx, int shallow);
void bender_nursery_ev_edges(BenderFiber *fiber, BenderNurseryEmit emit, void *ctx);
void bender_nursery_proc_roots(BenderNurseryEmit emit, void *ctx, int cache, int parked, int batch);
void bender_nursery_proc_mailbox(struct BenderProcess *proc, BenderNurseryEmit emit, void *ctx);
void bender_nursery_end(void);
void bender_nursery_push(void *holder, int kind);
void bender_nursery_pop(void);
void bender_nursery_edge(BenderNurseryEdgeKind kind, Bender value, void *raw);
/* Dispatch kinds: 0 abstract gcmark, 1 fiber event MARK. A later independent
 * walker must require a record for every reachable callback-bearing holder.
 * 1 = recorded (including empty), 0 = missing, -1 = indeterminate.
 * Runtime-off also returns indeterminate, not a vacuous success. */
int bender_nursery_replay(void *holder, int kind, BenderNurseryEmit emit, void *ctx);
BenderNurseryStats bender_nursery_stats(void);
#define BN_VERIFY(f,s) bender_nursery_verify(f,s)
#define BN_BEGIN() bender_nursery_begin()
#define BN_END() bender_nursery_end()
#define BN_EDGE(k,v,p) bender_nursery_edge(k,v,p)
#define BN_PUSH(p,k) bender_nursery_push(p,k)
#define BN_POP() bender_nursery_pop()
#define BN_RETURN() do { if (bender_vm.nursery_record) { fprintf(stderr, "nursery scaffolding: destructive object return\n"); abort(); } } while (0)
#else
#define BENDER_NURSERY_FIELD
#define BN_WEAK_BIRTH(t) ((void)0)
#define BN_STAMP(h) ((void)0)
#define BN_VERIFY(f,s) ((void)0)
#define BN_BEGIN() ((void)0)
#define BN_END() ((void)0)
#define BN_EDGE(k,v,p) ((void)0)
#define BN_PUSH(p,k) ((void)0)
#define BN_POP() ((void)0)
#define BN_RETURN() ((void)0)
#endif
#define BN_TICKET_CLEAN(s) ((void)0)
#if BENDER_NURSERY_PAGES
#undef BN_TICKET_CLEAN
#define BN_TICKET_CLEAN(s) ((s)->stats.clean = 1)
#ifndef BENDER_AMALG
#include "gc_nursery_ticket.h"
#endif
#undef BENDER_NURSERY_FIELD
#if BENDER_NURSERY_COUNT
#define BENDER_NURSERY_FIELD void *nursery_record; uint64_t nursery_collection; int nursery_weak_hazard; BenderNurseryDecision nursery_decision;
#define BN_TICKET_EVIDENCE(t) do { BenderNurseryStats st = bender_nursery_stats(); (t).collection = bender_vm.nursery_collection; (t).expected_collection = bender_vm.nursery_decision.ticket.expected_collection; (t).full = !!BN_FULL_TRACING_ACTIVE(); (t).drains = st.clean; (t).dispatch = st.clean; (t).oracle = st.clean; (t).storage = !st.incomplete && !!bender_vm.nursery_record; (t).weak_safe = !bender_vm.nursery_weak_hazard; } while (0)
#else
#define BENDER_NURSERY_FIELD BenderNurseryDecision nursery_decision;
#define BN_TICKET_EVIDENCE(t) ((void)0)
#endif
#define BN_TICKET_CONSUME(s) do { BenderNurseryTicket t = {0}; BN_TICKET_EVIDENCE(t); t.global_major = !(s) && !bender_vm.gc_minor_phase; if (bender_vm.slab_state) { BenderNurseryPages *p = &((BenderSlabState *)bender_vm.slab_state)->nursery_pages; t.page_generation = bender_np_generation_evidence(p); t.registry = bender_np_registry_evidence(p); } t.summary = bender_vm.slab_state && bender_np_summary_safe(&((BenderSlabState *)bender_vm.slab_state)->nursery_pages); t.xfb = !bender_vm.slab_state || !((BenderSlabState *)bender_vm.slab_state)->xfb_stuck; bender_vm.nursery_decision.ticket = t; bender_vm.nursery_decision.result = bn_ticket_check(&t, bender_vm.nursery_decision.refused); } while (0)
#undef BN_BEGIN
#if BENDER_NURSERY_COUNT
#define BN_BEGIN() do { if (bender_vm.slab_state) ((BenderSlabState *)bender_vm.slab_state)->nursery_pages.summary_valid = 0; bender_nursery_begin(); bender_vm.nursery_decision.ticket.expected_collection = bender_vm.nursery_collection; } while (0)
#else
#define BN_BEGIN() ((void)0)
#endif
#undef BN_VERIFY
#if BENDER_NURSERY_COUNT
#define BN_VERIFY(f,s) do { bender_nursery_verify(f,s); BN_TICKET_CONSUME(s); } while (0)
#else
#define BN_VERIFY(f,s) BN_TICKET_CONSUME(s)
#endif
#endif
#endif

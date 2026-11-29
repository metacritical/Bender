/* AI-authored step-2 scaffolding, NOT a completeness oracle. No roots or census.
 * Sessions own raw storage per VM; replay observes dispatch-time values, never
 * calls callbacks or marks. Callers must replay before sweep and end before
 * object reuse. Destructive callback mutation is unsupported. */
#ifndef BENDER_GC_NURSERY_H
#define BENDER_GC_NURSERY_H
#ifndef BENDER_NURSERY_COUNT
#define BENDER_NURSERY_COUNT 0
#endif
#if BENDER_NURSERY_COUNT
#define BENDER_NURSERY_FIELD void *nursery_record;
typedef enum { BN_VALUE, BN_FUNCDEF, BN_SHALLOW } BenderNurseryEdgeKind;
typedef struct { BenderNurseryEdgeKind kind; Bender value; void *raw; } BenderNurseryEdge;
typedef void (*BenderNurseryEmit)(const BenderNurseryEdge *, void *);
typedef struct {
    size_t bytes, peak, cap, dispatches, edges, dispatch_capacity, edge_capacity;
    size_t dispatch_size, edge_size;
    int incomplete;
} BenderNurseryStats;
void bender_nursery_begin(void);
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
#define BN_BEGIN() bender_nursery_begin()
#define BN_END() bender_nursery_end()
#define BN_EDGE(k,v,p) bender_nursery_edge(k,v,p)
#define BN_PUSH(p,k) bender_nursery_push(p,k)
#define BN_POP() bender_nursery_pop()
#define BN_RETURN() do { if (bender_vm.nursery_record) { fprintf(stderr, "nursery scaffolding: destructive object return\n"); abort(); } } while (0)
#else
#define BENDER_NURSERY_FIELD
#define BN_BEGIN() ((void)0)
#define BN_END() ((void)0)
#define BN_EDGE(k,v,p) ((void)0)
#define BN_PUSH(p,k) ((void)0)
#define BN_POP() ((void)0)
#define BN_RETURN() ((void)0)
#endif
#endif

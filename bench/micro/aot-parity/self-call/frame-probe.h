/* AI-authored audit instrumentation; absent from the timed archive. */
#ifdef FIB_FRAME_AUDIT
typedef struct {
    unsigned entries, push[2], pop[2], park[2], gc[2], growth_exits;
} FibFrameCounts;
extern FibFrameCounts ff_counts;
void ff_poll(BenderFiber *, uint32_t *, int);
void ff_gate(BenderFiber *, int, int, int);
void ff_cap(BenderFiber *, uint32_t *, int);
#define FF_COUNT(field) (++ff_counts.field)
#define FF_POLL(f, pc, native) ff_poll((f), (pc), (native))
#define FF_GATE(f, kind, native, phase) ff_gate((f), (kind), (native), (phase))
#define FF_CAP(capped, f, pc, kind) do { if (capped) ff_cap((f), (pc), (kind)); } while (0)
#else
#define FF_COUNT(field) ((void)0)
#define FF_POLL(f, pc, native) ((void)0)
#define FF_GATE(f, kind, native, phase) ((void)0)
#define FF_CAP(capped, f, pc, kind) ((void)0)
#endif

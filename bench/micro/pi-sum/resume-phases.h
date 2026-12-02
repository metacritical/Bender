/* AI-authored single-lane pi-sum diagnostic. Included only by a scratch
 * runtime and its matching generated executor, never by the normal build. */
#include <mach/mach_time.h>

enum pi_phase {
    PI_RESUME, PI_DISPATCH, PI_EXECUTOR, PI_GUARDS, PI_BODY,
    PI_PUBLISH, PI_VM_RETURN, PI_UNWIND, PI_PHASE_COUNT
};
extern int pi_sampling;
extern void pi_mark_phase(enum pi_phase phase);
#define PI_PHASE(phase) do { if (pi_sampling) pi_mark_phase(phase); } while (0)

#ifdef PI_PHASE_RUNTIME
int pi_sampling;
static int enabled;
static BenderFiber *previous;
static uint64_t observed, samples, strips, current_strips, previous_tick;
static uint64_t totals[PI_PHASE_COUNT], current[PI_PHASE_COUNT];
static enum pi_phase previous_phase;

__attribute__((constructor)) static void setup_phase_probe(void) {
    enabled = getenv("PI_MEASURE_TURNS") != NULL;
}

void pi_mark_phase(enum pi_phase phase) {
    uint64_t now = mach_absolute_time();
    current[previous_phase] += now - previous_tick;
    previous_tick = now;
    previous_phase = phase;
    current_strips += phase == PI_BODY;
}

static void before_resume(BenderFiber *fiber) {
    if (enabled && fiber == previous && ++observed % 29 == 0) {
        memset(current, 0, sizeof(current));
        current_strips = 0;
        pi_sampling = 1;
        previous_phase = PI_RESUME;
        previous_tick = mach_absolute_time();
    }
}

static void after_resume(BenderFiber *fiber, BenderSignal sig) {
    if (pi_sampling) {
        pi_mark_phase(PI_RESUME);
        pi_sampling = 0;
        if (sig == BENDER_SIGNAL_INTERRUPT && current_strips) {
            for (int i = 0; i < PI_PHASE_COUNT; ++i) totals[i] += current[i];
            strips += current_strips;
            samples++;
        }
    }
    previous = sig == BENDER_SIGNAL_INTERRUPT ? fiber : NULL;
}

__attribute__((destructor)) static void report_phases(void) {
    if (!enabled) return;
    mach_timebase_info_data_t scale;
    mach_timebase_info(&scale);
    fprintf(stderr, "phases %llu %llu %llu", (unsigned long long)observed,
            (unsigned long long)samples, (unsigned long long)strips);
    for (int i = 0; i < PI_PHASE_COUNT; ++i)
        fprintf(stderr, " %.4f", (double)totals[i] * scale.numer / scale.denom / (samples ? samples : 1));
    fputc('\n', stderr);
}
#endif

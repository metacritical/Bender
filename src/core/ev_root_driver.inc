/* AI-authored root-only scheduler path. In the amalgamation this follows
 * the existing hot functions, matching the same-section scheduler probe. */
#if defined(_MSC_VER)
#define BENDER_ROOT_NOINLINE __declspec(noinline)
#elif defined(__GNUC__)
#define BENDER_ROOT_NOINLINE __attribute__((noinline))
#else
#define BENDER_ROOT_NOINLINE
#endif

BENDER_HOT BENDER_ROOT_NOINLINE static BenderFiber *bender_run_root_turns(int drive) {
    int uncontested;
    const int owned = 1; /* AI-authored: an owned loop (quantum_refill.c) */
bender_next_turn:
    uncontested = 0;
#define BENDER_ROOT_TURN_BODY
#include "ev_turn_body.inc"
#undef BENDER_ROOT_TURN_BODY
}

#ifdef BENDER_AMALG
static
#elif defined(__GNUC__) && !defined(_WIN32)
__attribute__((visibility("hidden")))
#endif
BENDER_HOT BENDER_ROOT_NOINLINE void bender_root_turn_driver(void) {
    const char *v = getenv("BENDER_ROOT_TURN_REUSE");
    if (!v || strcmp(v, "1") || bender_vm.fiber || bender_vm.stackn || bender_vm.lane_id != 0) {
        bender_loop();
        return;
    }
    while (!bender_loop_done()) {
        /* One full turn plus at most eight restarts. */
        BenderFiber *interrupted = bender_run_root_turns(8);
        if (interrupted) bender_schedule(interrupted, bender_wrap_nil());
    }
    bender_quantum_auto_loop_exit();
}

#undef BENDER_ROOT_NOINLINE

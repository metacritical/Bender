/* AI-authored Stage 2B.1 private controls; no runtime API. */
#ifndef COMPACT_FOOTPRINT_ALLOC_LEDGER_H
#define COMPACT_FOOTPRINT_ALLOC_LEDGER_H
#include <stddef.h>
#include <stdint.h>

struct mach_header_64;

enum {
    CFA_FOREIGN = 1u << 0, CFA_NESTED = 1u << 1, CFA_UNSUPPORTED = 1u << 2,
    CFA_EXCLUDED_KEY = 1u << 3, CFA_OOM = 1u << 4, CFA_OVERFLOW = 1u << 5,
    CFA_TABLE = 1u << 6, CFA_CONTROL = 1u << 7
};

typedef struct {
    size_t current, peak, phase_peak, live, successes, retires, null_frees;
    size_t table_bss, other_observer_bss;
    unsigned phase;
} CFASnapshot;

/* The synthetic model needs the shared counts and reason bits, but not
 * Darwin observer declarations or weak imports. */
#if !defined(CFA_PURE_MODEL_TEST)
#if defined(CFA_OBSERVER_BUILD)
#define CFA_CONTROL_VIS __attribute__((visibility("default")))
#else
#define CFA_CONTROL_VIS __attribute__((weak_import))
#endif

/* Check all three imports before calling any. One fresh process per arm.
 * Caller ensures externally quiescent main-owner control boundaries: no
 * concurrent hooks, signal-driven activity, allocator reentry or fork.
 * Invalid snapshot returns reason bits and leaves *out untouched. Stop
 * disarms even an invalid epoch, but only from a valid control boundary. */
/* Trusted test driver supplies its linker-defined executable header and an
 * address of its own code in __TEXT,__text. These are not arbitrary inputs. */
CFA_CONTROL_VIS int cfa_arm_v2(const struct mach_header_64 *header, uintptr_t code_anchor);
CFA_CONTROL_VIS unsigned cfa_sample(CFASnapshot *out, int stop);
CFA_CONTROL_VIS unsigned cfa_phase(void);
#undef CFA_CONTROL_VIS
#endif /* !CFA_PURE_MODEL_TEST */
#endif

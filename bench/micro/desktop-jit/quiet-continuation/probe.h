/* AI-authored scratch-only host/VM/DSO interfaces. */
#ifndef QUIET_CONTINUATION_PROBE_H
#define QUIET_CONTINUATION_PROBE_H
#include <bender.h>

enum { QT_OFF, QT_TRAMPOLINE, QT_CARRY };
enum { QT_CLOSED, QT_PEER, QT_TIMER, QT_INTERRUPT, QT_INTERRUPT_DUE, QT_INTERRUPT_RETRY, QT_MUTATION };
enum { QT_LATCH = 9, QT_SLOTS = 9, QT_WORDS = 11, QT_CREDIT = 200 };

typedef struct {
    uint64_t edges, fallbacks, ops, vmexits, conts, retries;
    uint64_t retired[QT_WORDS];
} QuietUnitStats;

BENDER_API void qt_before_last(BenderFiber *f);
BENDER_API void qt_before_retry(BenderFiber *f, uint64_t retries);
BENDER_API int qt_terminal(BenderFiber *f, BenderFuncDef *d, uint32_t *pc, int32_t before);
int qt_drive(BenderFiber *f, BenderFiber *peer, const BenderNativeCode *code, int mode, int test);
void qt_report(void);
#endif

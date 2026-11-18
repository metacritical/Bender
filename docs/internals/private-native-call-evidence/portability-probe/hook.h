#ifndef AI_PRIVATE_GC_TEST_H
#define AI_PRIVATE_GC_TEST_H
#include <bender.h>
void test_private_gate_hook(BenderFiber *, int, int);
void test_private_budget_hook(BenderFiber *, uint32_t *, int);
#define BENDER_NATIVE_PRIVATE_BUDGET_HOOK(fiber,pc,limit) test_private_budget_hook((fiber),(pc),(limit))
#define BENDER_NATIVE_PRIVATE_GATE_HOOK(fiber,stage,phase) test_private_gate_hook((fiber),(stage),(phase))
#define BENDER_NATIVE_RETURN_GC_HOOK(fiber,native_path,phase) test_private_gate_hook((fiber),2,(phase))
#endif
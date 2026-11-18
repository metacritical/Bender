#ifndef AI_RETURN_GC_TEST_H
#define AI_RETURN_GC_TEST_H
#include <bender.h>
void test_return_gc_hook(BenderFiber *, int, int);
#define BENDER_NATIVE_RETURN_GC_HOOK(fiber,native_path,phase) test_return_gc_hook((fiber),(native_path),(phase))
#endif
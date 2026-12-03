/* AI-authored research backend: no C front end or dylib generation. */
#ifndef BENDER_JIT_ORC_LEAF_H
#define BENDER_JIT_ORC_LEAF_H
#include <llvm-c/Analysis.h>
#include <llvm-c/Core.h>
#include <llvm-c/LLJIT.h>
#include <llvm-c/Target.h>

typedef void (*AJCLeaf)(double *);
static pthread_once_t aj_orc_once = PTHREAD_ONCE_INIT;
static int aj_orc_supported;

static void aj_orc_init(void) {
    aj_orc_supported = !LLVMInitializeNativeTarget() && !LLVMInitializeNativeAsmPrinter();
}

static int aj_orc_error(LLVMErrorRef err) {
    if (!err) return 0;
    char *message = LLVMGetErrorMessage(err);
    if (getenv("BENDER_JIT_REPORT")) fprintf(stderr, "orc-jit: %s\n", message);
    LLVMDisposeErrorMessage(message);
    return 1;
}

static LLVMModuleRef aj_orc_module(LLVMContextRef ctx, LLVMOrcLLJITRef jit,
                                   const uint32_t *w, unsigned n, unsigned inputs, unsigned dirty) {
    LLVMModuleRef m = LLVMModuleCreateWithNameInContext("bender_numeric_leaf", ctx);
    LLVMSetTarget(m, LLVMOrcLLJITGetTripleString(jit));
    LLVMSetDataLayout(m, LLVMOrcLLJITGetDataLayoutStr(jit));
    LLVMTypeRef doub = LLVMDoubleTypeInContext(ctx), ptr = LLVMPointerTypeInContext(ctx, 0);
    LLVMTypeRef idx = LLVMInt32TypeInContext(ctx);
    LLVMTypeRef sig = LLVMFunctionType(LLVMVoidTypeInContext(ctx), &ptr, 1, 0);
    LLVMValueRef fn = LLVMAddFunction(m, "bender_jit_numeric_leaf", sig);
    LLVMValueRef base = LLVMGetParam(fn, 0), slots[8] = {0}, addr[8] = {0};
    LLVMBuilderRef b = LLVMCreateBuilderInContext(ctx);
    LLVMPositionBuilderAtEnd(b, LLVMAppendBasicBlockInContext(ctx, fn, "entry"));
    for (unsigned s = 0; s < 8; ++s) {
        if (!(((inputs | dirty) >> s) & 1)) continue;
        LLVMValueRef i = LLVMConstInt(idx, s, 0);
        addr[s] = LLVMBuildGEP2(b, doub, base, &i, 1, "");
        if ((inputs >> s) & 1) slots[s] = LLVMBuildLoad2(b, doub, addr[s], "");
    }
    for (unsigned i = 0; i < n; ++i) {
        uint32_t v = w[i];
        unsigned a = (v >> 8) & 255, l = (v >> 16) & 255, r = v >> 24;
        /* Driven only by the common verified bounded plan. No fast-math
         * flags, contraction, comparisons or external calls are emitted. */
        switch (v & 255) {
            case JOP_ADD: case JOP_ADD_NUM: slots[a] = LLVMBuildFAdd(b, slots[l], slots[r], ""); break;
            case JOP_SUBTRACT: case JOP_SUBTRACT_NUM: slots[a] = LLVMBuildFSub(b, slots[l], slots[r], ""); break;
            case JOP_MULTIPLY: case JOP_MULTIPLY_NUM: slots[a] = LLVMBuildFMul(b, slots[l], slots[r], ""); break;
            default: LLVMDisposeBuilder(b); LLVMDisposeModule(m); return NULL;
        }
    }
    for (unsigned s = 0; s < 8; ++s)
        if ((dirty >> s) & 1) LLVMBuildStore(b, slots[s], addr[s]);
    LLVMBuildRetVoid(b);
    LLVMDisposeBuilder(b);
    if (LLVMVerifyModule(m, LLVMReturnStatusAction, NULL)) { LLVMDisposeModule(m); return NULL; }
    return m;
}

static AJCLeaf aj_orc_compile(const uint32_t *words, unsigned n, unsigned inputs, unsigned dirty, void **owner) {
    pthread_once(&aj_orc_once, aj_orc_init);
    if (!aj_orc_supported) return NULL;
    /* One isolated instance per admitted shape. Do not expose host symbol
     * resolution to generated code. Retain the instance after publication. */
    LLVMOrcLLJITRef jit;
    if (aj_orc_error(LLVMOrcCreateLLJIT(&jit, NULL))) return NULL;
    LLVMContextRef local = LLVMContextCreate();
    LLVMModuleRef m = aj_orc_module(local, jit, words, n, inputs, dirty);
    LLVMOrcExecutorAddress addr = 0;
    int ready = 0;
    if (m) {
        LLVMOrcThreadSafeContextRef ctx = LLVMOrcCreateNewThreadSafeContextFromLLVMContext(local);
        LLVMOrcThreadSafeModuleRef tsm = LLVMOrcCreateNewThreadSafeModule(m, ctx);
        LLVMOrcDisposeThreadSafeContext(ctx);
        ready = !aj_orc_error(LLVMOrcLLJITAddLLVMIRModule(jit, LLVMOrcLLJITGetMainJITDylib(jit), tsm)) &&
                !aj_orc_error(LLVMOrcLLJITLookup(jit, &addr, "bender_jit_numeric_leaf")) && addr;
    } else LLVMContextDispose(local);
    if (!ready) { aj_orc_error(LLVMOrcDisposeLLJIT(jit)); return NULL; }
    *owner = jit;
    return (AJCLeaf)(uintptr_t)addr;
}
#endif

/* AI-authored differential fixture. stdout is a stable oracle transcript. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <fenv.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef SHARED_NATIVE
#include DIVIDE_C
#endif
static double number(uint64_t bits) { double d; memcpy(&d, &bits, 8); return d; }
static uint64_t bits(double d) { uint64_t b; memcpy(&b, &d, 8); return b; }
static uint64_t cases[] = {0, UINT64_C(0x8000000000000000), UINT64_C(0x3ff0000000000000), UINT64_C(0xbff0000000000000), UINT64_C(0x4000000000000000), UINT64_C(0x3fe0000000000000), UINT64_C(0x7ff0000000000000), UINT64_C(0xfff0000000000000), UINT64_C(0x7ff8000000000001), UINT64_C(0x7ff8000000001234), UINT64_C(0xfff8000000000022), UINT64_C(0x7ff0000000000001), UINT64_C(0xfff0000000000001), UINT64_C(1), UINT64_C(0x8000000000000001), UINT64_C(0x0010000000000000), UINT64_C(0x7fefffffffffffff)};
int main(void) {
    assert(!bender_init());
    fprintf(stderr, "fegetround=%d", fegetround());
#if defined(__aarch64__)
    unsigned long fpcr; __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    fprintf(stderr, " FPCR=0x%lx DN=%lu", fpcr, (fpcr >> 25) & 1);
#endif
    fputc('\n', stderr);
    BenderTable *env = bender_core_env(NULL); bender_gcroot(bender_wrap_table(env));
    for (int op = 0; op < 257; ++op) {
        char form[160];
        if (!op) snprintf(form, sizeof form, "(asm {:arity 2 :slotcount 2 :bytecode '[(div 0 0 1) (ret 0) (jmp 0)]})");
        else snprintf(form, sizeof form, "(asm {:arity 2 :slotcount 2 :bytecode '[(divim 0 0 %d) (ret 0) (jmp 0)]})", op - 129);
        Bender v; assert(!bender_dostring(env, form, "divide-shared", &v)); BenderFunction *fn = bender_unwrap_function(v); bender_gcroot(v);
        for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) for (size_t j = 0; j < (op ? 1 : sizeof cases / sizeof *cases); ++j) {
            Bender args[] = {bender_wrap_number(number(cases[i])), bender_wrap_number(number(cases[j]))};
            if (!bender_checktype(args[0], BENDER_NUMBER) || !bender_checktype(args[1], BENDER_NUMBER)) { fprintf(stderr, "unrepresentable op=%d i=%zu j=%zu\n", op, i, j); continue; }
            Bender result;
#ifdef SHARED_NATIVE
            BenderFiber *f = bender_fiber(fn, 64, 2, args); bender_gcroot(bender_wrap_fiber(f));
            Bender *s = f->data + f->frame; uint32_t *pc = fn->def->bytecode;
            assert(divide_executors[op](f, fn->def, &pc) == BENDER_NATIVE_VM);
            if (getenv("DIVIDE_TEST_KILL")) {
                assert(pc == fn->def->bytecode);
                assert(bits(bender_unwrap_number(s[0])) == bits(bender_unwrap_number(args[0])));
                assert(bits(bender_unwrap_number(s[1])) == bits(bender_unwrap_number(args[1])));
                bender_gcunroot(bender_wrap_fiber(f)); continue;
            }
            assert(pc == fn->def->bytecode + 1); result = s[0]; bender_gcunroot(bender_wrap_fiber(f));
#else
            assert(bender_pcall(fn, 2, args, &result, NULL) == BENDER_SIGNAL_OK);
#endif
            printf("%d %zu %zu %d %016" PRIx64 "\n", op, i, j, (int)bender_type(result), bits(bender_unwrap_number(result)));
        }
        bender_gcunroot(v);
    }
    bender_deinit(); return 0;
}

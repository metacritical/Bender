/* AI-authored explicit destination/callee/key slot-alias tests. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include ALIAS_C
int main(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL); bender_gcroot(bender_wrap_table(env));
    const char *forms[] = {
        "(asm {:arity 2 :slotcount 2 :bytecode '[(call1 0 0 1) (ret 0) (jmp 0)]})",
        "(asm {:arity 2 :slotcount 2 :bytecode '[(call1 1 0 1) (ret 1) (jmp 0)]})",
        "(asm {:arity 2 :slotcount 2 :bytecode '[(call1 1 0 0) (ret 1) (jmp 0)]})"};
    BenderNativeExecutor exec[] = {nx_960, nx_961, nx_962};
    BenderArray *arr = bender_array(2); bender_array_push(arr, bender_wrap_integer(47));
    Bender args[] = {bender_wrap_array(arr), bender_wrap_integer(0)}; bender_gcroot(args[0]);
    for (int i = 0; i < 3; ++i) {
        Bender value; assert(!bender_dostring(env, forms[i], "alias", &value)); bender_gcroot(value);
        BenderFunction *fn = bender_unwrap_function(value);
        Bender vm; BenderSignal sig = bender_pcall(fn, 2, args, &vm, NULL);
        BenderFiber *f = bender_fiber(fn, 64, 2, args); assert(f); bender_gcroot(bender_wrap_fiber(f));
        Bender *slots = f->data + f->frame; Bender before0 = slots[0], before1 = slots[1];
        int top = f->stacktop; uint32_t *pc = fn->def->bytecode;
        bender_vm.quantum = 0; bender_vm.auto_suspend = 0;
        assert(exec[i](f, fn->def, &pc) == BENDER_NATIVE_VM);
        if (i < 2) {
            assert(sig == BENDER_SIGNAL_OK && pc == fn->def->bytecode + 1);
            assert(bender_equals(vm, slots[i]) && bender_unwrap_integer(vm) == 47);
            assert(f->stacktop == f->stackstart);
        } else {
            /* An array cannot simultaneously be its own integer key. The
             * shared slot must refuse without changing PC, slots, or stack. */
            assert(sig == BENDER_SIGNAL_ERROR && pc == fn->def->bytecode);
            assert(!memcmp(&before0, &slots[0], sizeof before0));
            assert(!memcmp(&before1, &slots[1], sizeof before1));
            assert(f->stacktop == top);
        }
        bender_gcunroot(bender_wrap_fiber(f)); bender_gcunroot(value);
    }
    bender_gcunroot(args[0]); puts("AI-authored array slot alias VM/native checks passed"); bender_deinit();
}

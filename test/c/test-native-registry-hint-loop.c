/* AI-authored deterministic live-frame, backedge resume, and recheck tests. */
#include <bender.h>
#include "state.h"
#include "fiber.h"
#include "native_registry_internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

extern void (*bender_native_registry_test_count_hook)(void);
static BenderNativeCode code;
static uint32_t words[128];
static uint64_t mask[2];
static BenderFunction *target;
static int entries, calls, publish_on_call, arm_park, hook_calls;
static uint64_t before_publication;
static BenderNativeStep execute(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    (void)f; (void)d; (void)pc; entries++; return BENDER_NATIVE_VM;
}
static const uint32_t other_words[] = {JOP_RETURN_NIL};
static const uint64_t other_mask[] = {1};
static const BenderNativeCode other = { .execute=execute, .words=other_words,
    .length=1, .region_mask=other_mask, .region_mask_words=1 };
static Bender callback(int32_t argc, Bender *argv) {
    (void)argv; assert(argc == 0); calls++;
    if (publish_on_call && calls == 1) {
        assert(!target->def->native_code);
        assert(target->def->native_attach_gen == bender_native_registry_generation());
        before_publication = bender_native_stat(BENDER_NATIVE_STAT_ATTACH_ATTEMPTS);
        bender_native_registry_add(&code);
    }
    if (arm_park && calls == 1) { bender_vm.quantum = 1; bender_vm.quantum_remaining = 1; }
    return bender_wrap_nil();
}
static void publish_hook(void) {
    hook_calls++;
    assert(!target->def->native_code);
    assert(target->def->native_attach_gen != bender_native_registry_generation());
    bender_native_registry_add(&code);
}
static void initialize(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL); bender_gcroot(bender_wrap_table(env));
    Bender out;
    const char *src = "(asm '{:arity 1 :slotcount 4 :bytecode [(ldi 1 0) (call 2 0) (addim 1 1 1) (ltim 3 1 4) (jmpif 3 -3) (ret 1)]})";
    assert(!bender_dostring(env, src, "hint-loop", &out));
    assert(bender_checktype(out, BENDER_FUNCTION));
    bender_gcroot(out); target = bender_unwrap_function(out);
    BenderFuncDef *d = target->def;
    assert(d->bytecode_length <= 128 && d->constants_length == 0);
    memcpy(words, d->bytecode, d->bytecode_length * sizeof *words);
    for (int i = 0; i < d->bytecode_length; ++i) mask[i/64] |= UINT64_C(1) << (i%64);
    code = (BenderNativeCode){.execute=execute, .words=words, .length=d->bytecode_length,
        .slotcount=d->slotcount, .arity=d->arity, .min_arity=d->min_arity,
        .max_arity=d->max_arity, .flags=d->flags, .constants_length=d->constants_length,
        .region_mask=mask, .region_mask_words=(d->bytecode_length+63)/64};
    assert(bender_native_matches(d, &code));
}
static BenderFiber *spawn(void) {
    Bender arg = bender_wrap_cfunction(callback);
    BenderFiber *f = bender_fiber(target, 64, 1, &arg);
    bender_gcroot(bender_wrap_fiber(f)); return f;
}
static void completed(BenderFiber *f) {
    Bender out;
    assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    assert(bender_checktype(out, BENDER_NUMBER) && bender_unwrap_number(out) == 4);
    assert(target->def->native_code == &code && entries > 0 && calls == 4);
}
int main(int argc, char **argv) {
    assert(argc == 2); initialize();
    /* Establish a nonempty registry and enable this VM's discovery flag. */
    bender_native_registry_add(&other);
    BenderFiber *f = spawn();
    if (!strcmp(argv[1], "frame")) {
        publish_on_call = 1;
        completed(f);
        assert(before_publication == 1);
        assert(bender_native_stat(BENDER_NATIVE_STAT_ATTACH_ATTEMPTS) == 2);
        puts("PASS live frame publication: one miss, one attachment, native entry, result 4");
    } else if (!strcmp(argv[1], "park")) {
        Bender out; arm_park = 1; bender_vm.quantum = 0;
        assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_INTERRUPT);
        BenderStackFrame *frame = bender_fiber_frame(f);
        assert(frame->func == target && (*frame->pc & 0xff) == JOP_JUMP_IF);
        assert(!target->def->native_code && !entries && calls == 1);
        assert(bender_native_stat(BENDER_NATIVE_STAT_ATTACH_ATTEMPTS) == 1);
        bender_native_registry_add(&code); bender_vm.quantum = 0;
        completed(f);
        assert(bender_native_stat(BENDER_NATIVE_STAT_ATTACH_ATTEMPTS) == 2);
        puts("PASS parked backward jump resumes, attaches, enters native, result 4");
    } else {
        assert(!strcmp(argv[1], "recheck"));
        bender_native_registry_test_count_hook = publish_hook;
        completed(f);
        assert(hook_calls == 1 && bender_native_registry_generation() == 2);
        assert(target->def->native_attach_gen == 2);
        assert(bender_native_stat(BENDER_NATIVE_STAT_ATTACH_ATTEMPTS) == 1);
        puts("PASS mismatch-to-locked-recheck publication observes newest generation");
    }
    bender_gcunroot(bender_wrap_fiber(f)); bender_deinit(); return 0;
}

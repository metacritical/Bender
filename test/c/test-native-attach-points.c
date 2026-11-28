/* AI-authored C1 attach-point regression (docs/internals/binary-trees-gap-design.md
 * section 4). A definition without a descriptor is probed for lazy attachment
 * when its frame is installed or resumed -- call, tail call, return into a
 * caller, run_vm entry, a taken backward branch, a native trampoline exit --
 * and never per dispatch. One mode per process; descriptors are
 * process-live. The fake executors record the PC of their first entry: an
 * attach point probes BEFORE the next dispatch, so native entry starts there,
 * one dispatch earlier than the former per-dispatch probe could. */
#include <bender.h>
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    BenderFunction *fn;
    BenderNativeCode code;
    uint32_t words[64];
    uint64_t mask[1];
    int entries, first_pc, chain_up;
} Target;
static Target targets[8];
static int ntargets;
static BenderTable *env;
static Target *to_publish, *on_entry_publish, *check_target;
static int pub_calls, check_calls, check_attached;

static Target *find(BenderFuncDef *d) {
    for (int i = 0; i < ntargets; i++) if (targets[i].fn->def == d) return &targets[i];
    return NULL;
}
static BenderNativeStep execute(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    Target *t = find(d);
    assert(t);
    if (t->entries++ == 0) t->first_pc = (int)(*pc - d->bytecode);
    if (t->chain_up && *pc == d->bytecode) {
        /* Run PC 0, (ldi 0 1), natively and stop at the unexecuted ret: the
         * trampoline pops into the caller (native return, chain up). */
        (f->data + f->frame)[0] = bender_wrap_number(1);
        *pc = d->bytecode + 1;
        if (on_entry_publish) { bender_native_registry_add(&on_entry_publish->code); on_entry_publish = NULL; }
    }
    return BENDER_NATIVE_VM;
}
static const uint32_t other_words[] = {JOP_RETURN_NIL};
static const uint64_t other_mask[] = {1};
static const BenderNativeCode other = {.execute = execute, .words = other_words, .length = 1,
    .region_mask = other_mask, .region_mask_words = 1};

static Target *target(const char *src, uint64_t mask) {
    Bender out;
    assert(!bender_dostring(env, src, "attach-points", &out));
    assert(bender_checktype(out, BENDER_FUNCTION));
    bender_gcroot(out);
    Target *t = &targets[ntargets++];
    t->fn = bender_unwrap_function(out);
    BenderFuncDef *d = t->fn->def;
    assert(d->bytecode_length <= 64 && d->constants_length == 0);
    memcpy(t->words, d->bytecode, d->bytecode_length * sizeof *t->words);
    t->mask[0] = mask;
    t->first_pc = -1;
    t->code = (BenderNativeCode){.execute = execute, .words = t->words, .length = d->bytecode_length,
        .slotcount = d->slotcount, .arity = d->arity, .min_arity = d->min_arity,
        .max_arity = d->max_arity, .flags = d->flags, .constants_length = 0,
        .region_mask = t->mask, .region_mask_words = 1};
    assert(bender_native_matches(d, &t->code));
    return t;
}
static Bender cb_publish(int32_t argc, Bender *argv) {
    (void)argc; (void)argv; pub_calls++;
    if (to_publish) {
        assert(!to_publish->fn->def->native_code);
        bender_native_registry_add(&to_publish->code);
        to_publish = NULL;
    }
    return bender_wrap_number(0);
}
static Bender cb_check(int32_t argc, Bender *argv) {
    (void)argc; (void)argv; check_calls++;
    if (check_attached) assert(check_target->fn->def->native_code == &check_target->code && check_target->entries > 0);
    else assert(!check_target->fn->def->native_code && !check_target->entries);
    return bender_wrap_nil();
}
static int park_calls;
static Bender cb_park(int32_t argc, Bender *argv) {
    (void)argc; (void)argv;
    /* Trip the very next poll: the following call's quantum check. */
    if (park_calls++ == 0) { bender_vm.quantum = 1; bender_vm.quantum_remaining = 1; }
    return bender_wrap_nil();
}
static double run(Target *t, int argc, const Bender *argv) {
    Bender out;
    BenderFiber *f = bender_fiber(t->fn, 64, argc, argv);
    bender_gcroot(bender_wrap_fiber(f));
    assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    bender_gcunroot(bender_wrap_fiber(f));
    return bender_checktype(out, BENDER_NUMBER) ? bender_unwrap_number(out) : -1;
}
static uint64_t stat(int which) { return bender_native_stat(which); }
static Bender fnv(Target *t) { return bender_wrap_function(t->fn); }
static int attached(Target *t) { return t->fn->def->native_code == &t->code; }

static void mode_call(void) {
    Target *k = target("(asm '{:arity 1 :slotcount 2 :bytecode [(call 1 0) (ret 1)]})", 0);
    Target *t = target("(asm '{:arity 0 :slotcount 1 :bytecode [(ldi 0 7) (ret 0)]})", 1);
    Target *k1 = target("(asm '{:arity 1 :slotcount 2 :bytecode [(calli 1 0 5) (ret 1)]})", 0);
    Target *t1 = target("(asm '{:arity 1 :slotcount 1 :bytecode [(addim 0 0 1) (ret 0)]})", 1);
    bender_native_registry_add(&other);
    Bender a = fnv(t), a1 = fnv(t1);
    assert(run(k, 1, &a) == 7 && run(k1, 1, &a1) == 6);
    assert(!attached(t) && !attached(t1) && stat(BENDER_NATIVE_STAT_ATTACH_ATTEMPTS) == 4);
    bender_native_registry_add(&t->code); bender_native_registry_add(&t1->code);
    assert(run(k, 1, &a) == 7 && run(k1, 1, &a1) == 6);
    assert(attached(t) && t->first_pc == 0 && attached(t1) && t1->first_pc == 0);
    assert(stat(BENDER_NATIVE_STAT_ATTACH_ATTEMPTS) == 8 && stat(BENDER_NATIVE_STAT_ATTACH_ATTACHED) == 2);
    puts("PASS registered after first call: JOP_CALL and calli attach before the callee's PC 0");
}
static void mode_tail(void) {
    Target *k = target("(asm '{:arity 1 :slotcount 1 :bytecode [(tcall 0)]})", 0);
    Target *t = target("(asm '{:arity 0 :slotcount 1 :bytecode [(ldi 0 8) (ret 0)]})", 1);
    /* Descriptors refuse lds, so recursion passes the function itself. */
    Target *r = target("(asm '{:arity 3 :slotcount 5 :bytecode [(call 3 1) (eqim 3 0 0) (jmpno 3 2) "
                       "(ret 0) (subim 4 0 1) (push3 4 1 2) (tcall 2)]})", 1);
    bender_native_registry_add(&other);
    Bender a = fnv(t);
    assert(run(k, 1, &a) == 8 && !attached(t));
    bender_native_registry_add(&t->code);
    assert(run(k, 1, &a) == 8 && attached(t) && t->first_pc == 0);
    /* Tail recursion: the first activation's callback publishes; every
     * later activation is installed by a tail call and enters at PC 0. */
    Bender args[3] = {bender_wrap_number(4), bender_wrap_cfunction(cb_publish), fnv(r)};
    to_publish = r;
    assert(run(r, 3, args) == 0 && pub_calls == 5);
    assert(attached(r) && r->first_pc == 0 && r->entries == 4);
    puts("PASS tail call and tail recursion attach at the frame install");
}
static void mode_return(void) {
    Target *a = target("(asm '{:arity 2 :slotcount 4 :bytecode [(push 1) (call 2 0) (noop) (noop) (ldi 3 1) (ret 3)]})", 0x1c);
    Target *b = target("(asm '{:arity 1 :slotcount 2 :bytecode [(call 1 0) (ret 1)]})", 0);
    Target *a2 = target("(asm '{:arity 2 :slotcount 4 :bytecode [(push 1) (call 2 0) (noop) (noop) (ldi 3 2) (ret 3)]})", 0x1c);
    Target *b2 = target("(asm '{:arity 1 :slotcount 1 :bytecode [(tcall 0)]})", 0);
    Target *a3 = target("(asm '{:arity 2 :slotcount 4 :bytecode [(push 1) (call 2 0) (noop) (noop) (ldi 3 3) (ret 3)]})", 0x1c);
    Target *b3 = target("(asm '{:arity 1 :slotcount 2 :bytecode [(call 1 0) (retn)]})", 0);
    bender_native_registry_add(&other);
    /* The generation moves while a's frame is live (b's C callee); the
     * JOP_RETURN into a probes a, so it enters at the PC after its call. */
    Bender args[2] = {fnv(b), bender_wrap_cfunction(cb_publish)};
    to_publish = a;
    assert(run(a, 2, args) == 1 && pub_calls == 1);
    assert(attached(a) && a->first_pc == 2 && stat(BENDER_NATIVE_STAT_ATTACH_ATTEMPTS) == 3);
    /* Same through b2's JOP_TAILCALL of a C function, which returns into a2. */
    Bender args2[2] = {fnv(b2), bender_wrap_cfunction(cb_publish)};
    to_publish = a2;
    assert(run(a2, 2, args2) == 2 && pub_calls == 2);
    assert(attached(a2) && a2->first_pc == 2 && stat(BENDER_NATIVE_STAT_ATTACH_ATTEMPTS) == 6);
    /* And through b3's JOP_RETURN_NIL. */
    Bender args3[2] = {fnv(b3), bender_wrap_cfunction(cb_publish)};
    to_publish = a3;
    assert(run(a3, 2, args3) == 3 && pub_calls == 3);
    assert(attached(a3) && a3->first_pc == 2 && stat(BENDER_NATIVE_STAT_ATTACH_ATTEMPTS) == 9);
    assert(stat(BENDER_NATIVE_STAT_ATTACH_ATTACHED) == 3);
    puts("PASS live-frame publication attaches the caller on return (ret, retn, C tail call)");
}
static void mode_recursion(void) {
    Target *r = target("(asm '{:arity 3 :slotcount 5 :bytecode [(eqim 3 0 0) (jmpno 3 2) (tcall 1) "
                       "(subim 4 0 1) (push3 4 1 2) (call 4 2) (addim 4 4 1) (ret 4)]})", UINT64_C(1) << 6);
    bender_native_registry_add(&other);
    /* Six live frames when the base case tail-calls the publishing C
     * function; every return into a recursive frame, the first included,
     * then enters natively at the add after its call. */
    Bender args[3] = {bender_wrap_number(5), bender_wrap_cfunction(cb_publish), fnv(r)};
    to_publish = r;
    assert(run(r, 3, args) == 5 && pub_calls == 1);
    assert(attached(r) && r->first_pc == 6 && r->entries == 5);
    assert(stat(BENDER_NATIVE_STAT_ATTACH_ATTEMPTS) == 2);
    puts("PASS recursion: generation bump under live frames attaches at the first return");
}
static void mode_fiber(void) {
    Target *f = target("(asm '{:arity 0 :slotcount 1 :bytecode [(ldi 0 1) (ldi 0 2) (ret 0)]})", 3);
    /* Descriptors refuse sig: park at the second call's poll instead. */
    Target *y = target("(asm '{:arity 1 :slotcount 2 :bytecode [(call 1 0) (noop) (call 1 0) (ldi 1 5) (ret 1)]})", 0xc);
    bender_native_registry_add(&other);
    assert(run(f, 0, NULL) == 2 && !attached(f));
    bender_native_registry_add(&f->code);
    assert(run(f, 0, NULL) == 2 && attached(f) && f->first_pc == 0);
    /* A fiber parked at a call resumes into a definition published while it
     * was parked: run_vm entry attaches it before the re-executed call. */
    Bender out, park = bender_wrap_cfunction(cb_park);
    BenderFiber *fb = bender_fiber(y->fn, 64, 1, &park);
    bender_gcroot(bender_wrap_fiber(fb));
    assert(bender_continue(fb, bender_wrap_nil(), &out) == BENDER_SIGNAL_INTERRUPT);
    BenderStackFrame *frame = bender_fiber_frame(fb);
    assert(frame->func == y->fn && frame->pc == y->fn->def->bytecode + 2);
    assert(!attached(y) && !y->entries && park_calls == 1);
    bender_native_registry_add(&y->code);
    bender_vm.quantum = 0;
    assert(bender_continue(fb, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK && park_calls == 2);
    assert(bender_unwrap_number(out) == 5 && attached(y) && y->first_pc == 2);
    bender_gcunroot(bender_wrap_fiber(fb));
    assert(stat(BENDER_NATIVE_STAT_ATTACH_ATTEMPTS) == 4);
    puts("PASS fresh and parked fiber resume attach at run_vm entry");
}
static void mode_trampoline(void) {
    Target *q = target("(asm '{:arity 0 :slotcount 1 :bytecode [(ldi 0 1) (ret 0)]})", 1);
    Target *p = target("(asm '{:arity 1 :slotcount 2 :bytecode [(call 1 0) (noop) (noop) (ldi 1 9) (ret 1)]})", 0xe);
    assert(bender_vm.native_continuation);
    q->chain_up = 1;
    bender_native_registry_add(&other); bender_native_registry_add(&q->code);
    /* q's executor publishes p's descriptor and returns natively into p;
     * the trampoline then leaves the VM in p's frame, which is probed. */
    on_entry_publish = p;
    uint64_t returns = stat(BENDER_NATIVE_STAT_NATIVE_RETURNS);
    Bender a = fnv(q);
    assert(run(p, 1, &a) == 9 && q->entries == 1);
    assert(stat(BENDER_NATIVE_STAT_NATIVE_RETURNS) == returns + 1);
    assert(attached(p) && p->first_pc == 2 && stat(BENDER_NATIVE_STAT_ATTACH_ATTEMPTS) == 3);
    puts("PASS native return into a caller frame attaches it at the trampoline exit");
}
static void mode_backedge(void) {
    static const char *loops[] = {
        "(asm '{:arity 1 :slotcount 4 :bytecode [(ldi 1 0) (call 2 0) (addim 1 1 1) (ltim 3 1 4) (jmpno 3 2) (jmp -4) (ret 1)]})",
        "(asm '{:arity 1 :slotcount 4 :bytecode [(ldi 1 0) (call 2 0) (addim 1 1 1) (ltim 3 1 4) (jmpif 3 -3) (ret 1)]})",
        "(asm '{:arity 1 :slotcount 4 :bytecode [(ldi 1 0) (call 2 0) (addim 1 1 1) (gtim 3 1 3) (jmpno 3 -3) (ret 1)]})",
        "(asm '{:arity 1 :slotcount 5 :bytecode [(ldi 1 0) (call 2 0) (addim 1 1 1) (ldn 3) (ltim 4 1 4) (jmpif 4 2) (ldt 3) (jmpni 3 -6) (ret 1)]})",
        "(asm '{:arity 1 :slotcount 5 :bytecode [(ldi 1 0) (call 2 0) (addim 1 1 1) (ldt 3) (ltim 4 1 4) (jmpif 4 2) (ldn 3) (jmpnn 3 -6) (ret 1)]})",
    };
    Target *l[5];
    for (int i = 0; i < 5; i++) l[i] = target(loops[i], UINT64_C(0xff) >> (i < 3 ? 3 : 1));
    bender_native_registry_add(&other);
    Bender cb = bender_wrap_cfunction(cb_publish);
    for (int i = 0; i < 5; i++) {
        /* Published during the first iteration's call; the first taken
         * backward branch probes, so entry starts at the loop head. */
        to_publish = l[i]; pub_calls = 0;
        assert(run(l[i], 1, &cb) == 4 && pub_calls == 4);
        assert(attached(l[i]) && l[i]->first_pc == 1);
    }
    puts("PASS jmp, jmpif, jmpno, jmpni and jmpnn back edges attach a live loop");
}
static void mode_deferred(void) {
    Target *d = target("(asm '{:arity 2 :slotcount 3 :bytecode [(call 2 0) (noop) (call 2 1) (ret 2)]})", 6);
    bender_native_registry_add(&other);
    Bender args[2] = {bender_wrap_cfunction(cb_publish), bender_wrap_cfunction(cb_check)};
    /* Characterization: the forward remainder of the publishing activation
     * reaches no attach point, so it stays interpreted (no per-dispatch probe). */
    to_publish = d; check_target = d;
    assert(run(d, 2, args) == -1 && check_calls == 1 && !attached(d));
    check_attached = 1;
    assert(run(d, 2, args) == -1 && check_calls == 2 && attached(d) && d->first_pc == 1);
    puts("PASS straight-line publication is deferred to the next attach point");
}
int main(int argc, char **argv) {
    assert(argc == 2);
    assert(!bender_init());
    env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    bender_vm.quantum = 0; /* no scheduler interrupts except the one fiber mode arms */
    if (!strcmp(argv[1], "call")) mode_call();
    else if (!strcmp(argv[1], "tail")) mode_tail();
    else if (!strcmp(argv[1], "return")) mode_return();
    else if (!strcmp(argv[1], "recursion")) mode_recursion();
    else if (!strcmp(argv[1], "fiber")) mode_fiber();
    else if (!strcmp(argv[1], "trampoline")) mode_trampoline();
    else if (!strcmp(argv[1], "backedge")) mode_backedge();
    else { assert(!strcmp(argv[1], "deferred")); mode_deferred(); }
    bender_deinit();
    return 0;
}

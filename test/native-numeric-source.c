/* AI-authored source-descriptor differential and NORMAL pipeline activation.
 * No assembled/cloned FuncDef: every tested function is bender_dostring source.
 * The normal native_init registry publishes the callgraph-produced descriptor;
 * its successful-region hook is attributed to the exact source frame below. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static BenderFunction *target;
static uint64_t source_hits;
static void source_hook(BenderFiber *f, BenderFuncDef *d, int pc) {
    assert(pc == 2);
    if (target && d == target->def) {
        assert(bender_fiber_frame(f)->func == target);
        source_hits++;
    }
}
#define BENDER_NATIVE_NUMERIC_LOOP_HOOK(pc) source_hook(f, d, pc)
#include NATIVE_NUMERIC_SOURCE_RESIDENT_C
#include NATIVE_NUMERIC_SOURCE_GENERIC_C
#include NATIVE_NUMERIC_SOURCE_PIPELINE_C

#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_NUMERIC_LOOP) || BENDER_NATIVE_NUMERIC_LOOP)
#define EXPECT_RESIDENT 1
#else
#define EXPECT_RESIDENT 0
#endif

static char *read_source(const char *path) {
    FILE *fp = fopen(path, "rb"); assert(fp);
    assert(!fseek(fp, 0, SEEK_END));
    long size = ftell(fp); assert(size >= 0); rewind(fp);
    char *s = malloc((size_t)size + 1); assert(s);
    assert(fread(s, 1, (size_t)size, fp) == (size_t)size);
    fclose(fp); s[size] = 0; return s;
}
static BenderFunction *lookup(BenderTable *env, const char *name) {
    Bender x;
    assert(bender_resolve(env, bender_csymbol(name), &x));
    assert(bender_checktype(x, BENDER_FUNCTION));
    return bender_unwrap_function(x);
}
static BenderTable *load(const char *source) {
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    assert(BENDER_SIGNAL_OK == bender_dostring(env, source, "native-numeric-source.ben", NULL));
    return env;
}
static Bender *slots(BenderFiber *f) { return f->data + f->frame; }
static int pc_of(BenderFiber *f) {
    BenderStackFrame *fr = bender_fiber_frame(f);
    return (int)(fr->pc - fr->func->def->bytecode);
}
static void same_value(Bender a, Bender b) {
    assert(bender_type(a) == bender_type(b));
    if (bender_checktype(a, BENDER_NUMBER)) {
        double x = bender_unwrap_number(a), y = bender_unwrap_number(b);
        assert(!memcmp(&x, &y, sizeof x));
    } else assert(bender_equals(a, b));
}
static void same_parked(BenderFiber *a, BenderFiber *b) {
    assert(pc_of(a) == pc_of(b) && a->flags == b->flags);
    assert(a->frame == b->frame && a->stackstart == b->stackstart && a->stacktop == b->stacktop);
    for (int i = 0; i < target->def->slotcount; i++) same_value(slots(a)[i], slots(b)[i]);
}
static void identity(BenderFunction *fn, const BenderNativeCode *c) {
    BenderFuncDef *d = fn->def;
    assert(d->flags == c->flags); /* FULL flags, never masked. */
    assert(d->slotcount == c->slotcount && d->arity == c->arity);
    assert(d->min_arity == c->min_arity && d->max_arity == c->max_arity);
    assert(d->bytecode_length == c->length && d->constants_length == c->constants_length);
    assert(!memcmp(d->bytecode, c->words, (size_t)c->length * sizeof(uint32_t)));
    assert(d->environments_length == 0 && d->defs_length == 0);
    assert(bender_native_matches(d, c));
}
static void rejection_tests(BenderTable *env) {
    BenderFuncDef *d = target->def;
    BenderNativeCode altered = nx_9000_code;
    altered.flags ^= BENDER_FUNCDEF_FLAG_HASENVS;
    assert(!bender_native_matches(d, &altered)); /* no flag canonicalization */
    uint32_t saved = d->bytecode[4];
    d->bytecode[4] ^= 1u << 16;
    assert(!bender_native_register(target, &nx_9000_code));
    assert(!d->native_code);
    d->bytecode[4] = saved;
    /* Even a descriptor carrying the SAME breakpoint word must be refused
     * by the runtime opcode allowlist, not just by word inequality. */
    uint32_t debug_words[9];
    memcpy(debug_words, d->bytecode, sizeof debug_words);
    debug_words[2] |= 0x80;
    d->bytecode[2] = debug_words[2];
    assert(!bender_native_register(target, &nx_9000_code));
    altered = nx_9000_code; altered.words = debug_words;
    assert(!bender_native_matches(d, &altered));
    assert(!d->native_code);
    d->bytecode[2] = nx_9000_code.words[2];
    identity(target, &nx_9000_code);
    const char *names[] = {"source-needsenv", "source-optional", "source-vararg", "source-shape"};
    for (size_t i = 0; i < sizeof names / sizeof *names; i++)
        assert(!bender_native_matches(lookup(env, names[i])->def, &nx_9000_code));
}
static BenderFiber *spawn(double n, double scale, int entry) {
    Bender args[] = {bender_wrap_number(n), bender_wrap_number(scale)};
    BenderFiber *f = bender_fiber(target, 64, 2, args); assert(f);
    bender_gcroot(bender_wrap_fiber(f));
    for (int i = 2; i < 6; i++) slots(f)[i] = bender_wrap_nil();
    bender_fiber_frame(f)->pc = target->def->bytecode + entry;
    return f;
}
static void attach(int mode) {
    target->def->native_code = NULL;
    if (mode) assert(bender_native_register(target, mode == 1 ? &nx_9001_code : &nx_9000_code));
}
static void release(BenderFiber *f) { bender_gcunroot(bender_wrap_fiber(f)); }
static void breakpoint_suppresses_entry(void) {
    attach(2);
    uint32_t saved = target->def->bytecode[2];
    target->def->bytecode[2] |= 0x80;
    BenderFiber *f = spawn(4, 0.25, 0); Bender out;
    uint64_t before = source_hits;
    bender_vm.quantum = 0; bender_vm.quantum_inherit = 0;
    assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_DEBUG);
    assert(pc_of(f) == 2 && source_hits == before);
    target->def->bytecode[2] = saved;
    assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    same_value(out, bender_wrap_number(1.5));
    release(f);
}
static void interrupted_pair(int budget) {
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
    BenderFiber *f[3]; Bender out[3];
    for (int m = 0; m < 3; m++) f[m] = spawn(8, -0.25, 0);
    uint64_t before = source_hits;
    for (int m = 0; m < 3; m++) {
        attach(m); bender_vm.quantum = 1; bender_vm.quantum_inherit = budget;
        assert(bender_continue(f[m], bender_wrap_nil(), out + m) == BENDER_SIGNAL_INTERRUPT);
        assert(pc_of(f[m]) == 7);
        bender_collect();
    }
    assert((source_hits > before) == EXPECT_RESIDENT);
    same_parked(f[0], f[1]); same_parked(f[0], f[2]);
    /* Independent poll7 state oracle, including the unretired backedge. */
    same_value(slots(f[2])[0], bender_wrap_number(8));
    same_value(slots(f[2])[1], bender_wrap_number(-0.25));
    same_value(slots(f[2])[2], bender_wrap_number(budget == 1 ? 0.0 : -0.25));
    same_value(slots(f[2])[3], bender_wrap_number(budget));
    same_value(slots(f[2])[4], bender_wrap_true());
    same_value(slots(f[2])[5], bender_wrap_number(budget == 1 ? -0.0 : -0.25));
    bender_collect();
    for (int m = 0; m < 3; m++) {
        attach(m); bender_vm.quantum = 0; bender_vm.quantum_inherit = 0;
        assert(bender_continue(f[m], bender_wrap_nil(), out + m) == BENDER_SIGNAL_OK);
        same_value(out[m], bender_wrap_number(-7));
        release(f[m]);
    }
#else
    (void)budget;
#endif
}
static void zero_trip_roots(void) {
    BenderFiber *g = spawn(-0.0, -0.0, 2), *r = spawn(-0.0, -0.0, 2);
    Bender root = bender_wrap_table(bender_table(1));
    bender_gcroot(root);
    bender_table_put(bender_unwrap_table(root), bender_ckeywordv("alive"), bender_wrap_integer(73));
    for (int i = 0; i < 2; i++) {
        BenderFiber *f = i ? r : g;
        slots(f)[2] = bender_wrap_number(-0.0); slots(f)[3] = bender_wrap_number(-0.0);
        slots(f)[4] = bender_wrap_nil(); slots(f)[5] = root;
    }
    bender_gcunroot(root); /* Only the scanned fiber slots retain it now. */
    const BenderNativeCode *code[] = {&nx_9001_code, &nx_9000_code};
    for (int i = 0; i < 2; i++) {
        BenderFiber *f = i ? r : g;
        uint32_t *pc = bender_fiber_frame(f)->pc;
        assert(code[i]->execute(f, target->def, &pc) == BENDER_NATIVE_VM);
        bender_fiber_frame(f)->pc = pc;
        assert(pc_of(f) == 8);
    }
    same_parked(g, r); bender_collect(); same_parked(g, r);
    same_value(slots(r)[2], bender_wrap_number(-0.0));
    same_value(slots(r)[3], bender_wrap_number(-0.0));
    same_value(slots(r)[4], bender_wrap_false());
    assert(bender_unwrap_integer(bender_table_get(bender_unwrap_table(slots(r)[5]),
                                               bender_ckeywordv("alive"))) == 73);
    release(g); release(r);
}
static void pipeline_activation(const char *source) {
    BenderTable *env = load(source);
    target = lookup(env, "source-weighted");
    assert(!target->def->native_code);
    native_init(env); /* NORMAL generated registry, no explicit registration. */
    assert(bender_native_registry_count() > 0);
    uint64_t before = source_hits;
    BenderFiber *f = spawn(10, 0.25, 0); Bender out;
    bender_vm.quantum = 0; bender_vm.quantum_inherit = 0;
    assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    same_value(out, bender_wrap_number(11.25));
    assert(target->def->native_code);
    identity(target, target->def->native_code);
    assert(target->def->native_code != &nx_9000_code && target->def->native_code != &nx_9001_code);
    assert((source_hits > before) == EXPECT_RESIDENT);
    printf("source normal-pipeline activation: flags=%08x words=%d targeted-resident-hooks=%llu\n",
           (unsigned)target->def->flags, target->def->bytecode_length,
           (unsigned long long)(source_hits - before));
    release(f); bender_gcunroot(bender_wrap_table(env));
}
int main(int argc, char **argv) {
    assert(argc == 2); char *source = read_source(argv[1]);
    bender_init(); bender_vm.quantum = 0;
    BenderTable *env = load(source); target = lookup(env, "source-weighted");
    assert(bender_native_registry_count() == 0);
    assert(nx_9000_code.length == 9 && nx_9000_code.slotcount == 6);
    identity(target, &nx_9000_code); identity(target, &nx_9001_code);
    rejection_tests(env); breakpoint_suppresses_entry();
    interrupted_pair(1); interrupted_pair(2); zero_trip_roots();
    target->def->native_code = NULL;
    pipeline_activation(source);
    puts("source descriptors: full flags/words, poll7 full slots, GC, zero-trip roots and lazy pipeline passed");
    bender_gcunroot(bender_wrap_table(env)); free(source); bender_deinit(); return 0;
}

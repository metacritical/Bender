/* AI-authored standalone model: real emitted function and runtime value helpers;
 * not an interpreter differential or a production attachment test. */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
static int captured_test_pc = -1, captured_test_after;
#define CAPTURED_TEST_BUILD 1
#include "captured-generated.c"
int main(void) {
    Bender cells[32]; memset(cells, 0, sizeof cells);
    Bender envdata[5]; BenderFuncEnv env; memset(&env, 0, sizeof env);
    BenderFiber f; memset(&f, 0, sizeof f);
    BenderFuncDef d; memset(&d, 0, sizeof d);
    int32_t enclosing = -1;
    BenderSourceMapping sm[14]; memset(sm, 0, sizeof sm);
    BenderFunction *fn = calloc(1, sizeof(*fn) + sizeof(BenderFuncEnv *));
    assert(fn && sizeof(BenderStackFrame) <= BENDER_FRAME_SIZE * sizeof(Bender));
    d.bytecode = (uint32_t *)captured_words; d.bytecode_length = 14;
    d.flags = 0x60dc0000; d.slotcount = 4; d.environments = &enclosing;
    d.environments_length = 1; d.sourcemap = sm;
    fn->def = &d; fn->envs[0] = &env;
    f.data = cells; f.capacity = 32; f.frame = 8;
    BenderStackFrame *frame = (BenderStackFrame *)(cells + 8 - BENDER_FRAME_SIZE);
    frame->func = fn; env.length = 5; env.offset = 0; env.as.values = envdata;
    for (int i = 0; i < 5; i++) envdata[i] = bender_wrap_number((double)i + 1);
    for (int k = 0; k <= 12; ++k) for (int after = 0; after < 2; ++after) {
        envdata[4] = bender_wrap_number(5); uint32_t *pc = d.bytecode;
        captured_test_pc = k; captured_test_after = after;
        assert(captured_leaf(&f, &d, &pc) == BENDER_NATIVE_VM);
        assert(pc == d.bytecode + k + after);
        assert(bender_unwrap_number(envdata[4]) == ((k > 7 || (k == 7 && after)) ? 1 : 5));
    }
    captured_test_pc = -1; envdata[4] = bender_wrap_number(5);
    uint32_t *pc = d.bytecode; captured_leaf(&f, &d, &pc);
    assert(pc == d.bytecode + 13 && bender_unwrap_number(envdata[4]) == 1);
    env.offset = -8; env.as.fiber = &f; pc = d.bytecode;
    captured_leaf(&f, &d, &pc); assert(pc == d.bytecode && env.offset == -8);
    env.offset = 8; env.as.fiber = &f; pc = d.bytecode;
    captured_leaf(&f, &d, &pc); assert(pc == d.bytecode);
    env.offset = 0; env.as.values = envdata; env.length = 4; pc = d.bytecode;
    captured_leaf(&f, &d, &pc); assert(pc == d.bytecode);
    env.length = 5; envdata[1] = bender_wrap_number(INFINITY); pc = d.bytecode;
    captured_leaf(&f, &d, &pc); assert(pc == d.bytecode);
    envdata[1] = bender_wrap_nil(); pc = d.bytecode;
    captured_leaf(&f, &d, &pc); assert(pc == d.bytecode);
    /* Partial overlap is refused; an unrelated same-fiber range is accepted. */
    env.offset = 5; env.as.fiber = &f; pc = d.bytecode;
    captured_leaf(&f, &d, &pc); assert(pc == d.bytecode);
    /* Unowned but in-capacity positive offsets are also refused. */
    env.offset = 16; pc = d.bytecode;
    captured_leaf(&f, &d, &pc); assert(pc == d.bytecode);
    /* A live earlier frame with matching owner metadata is allowed. */
    BenderFuncDef parentdef; memset(&parentdef, 0, sizeof parentdef); parentdef.slotcount = 5;
    BenderFunction parentfn; memset(&parentfn, 0, sizeof parentfn); parentfn.def = &parentdef;
    f.frame = 16;
    BenderStackFrame *callee = (BenderStackFrame *)(cells + 12);
    callee->func = fn; callee->prevframe = 5;
    BenderStackFrame *owner = (BenderStackFrame *)(cells + 1);
    owner->func = &parentfn; owner->env = &env; owner->prevframe = 0;
    env.offset = 5; env.as.fiber = &f;
    for (int i = 0; i < 5; ++i) cells[5 + i] = bender_wrap_number(i + 1);
    pc = d.bytecode; captured_leaf(&f, &d, &pc);
    assert(pc == d.bytecode + 13 && bender_unwrap_number(cells[9]) == 1);
    f.frame = 8; frame->func = fn;
    /* Zero divisor is refused before executing any original instruction. */
    env.offset = 0; env.as.values = envdata;
    for (int i = 0; i < 5; ++i) envdata[i] = bender_wrap_number(i + 1);
    envdata[1] = bender_wrap_number(0); pc = d.bytecode;
    captured_leaf(&f, &d, &pc); assert(pc == d.bytecode);
    assert(bender_unwrap_number(envdata[4]) == 5);
    /* Domain rejection is at entry before any slot or capture mutation. */
    envdata[1] = bender_wrap_number(1);
    envdata[2] = bender_wrap_number(1e101); envdata[4] = bender_wrap_number(5);
    cells[8] = bender_wrap_number(77); pc = d.bytecode;
    captured_leaf(&f, &d, &pc);
    assert(pc == d.bytecode && bender_unwrap_number(cells[8]) == 77 &&
           bender_unwrap_number(envdata[4]) == 5);
    /* FASTA's actual captured constants and initial seed exercise this domain. */
    envdata[1] = bender_wrap_number(139968); envdata[2] = bender_wrap_number(3877);
    envdata[3] = bender_wrap_number(29573); envdata[4] = bender_wrap_number(42);
    pc = d.bytecode; captured_leaf(&f, &d, &pc);
    assert(pc == d.bytecode + 13);
    assert(bender_unwrap_number(envdata[4]) == 52439);
    assert(bender_unwrap_number(cells[9]) == 52439.0 / 139968.0);
    /* Mutation of any raw word is rejected before reading captures. */
    uint32_t altered[14]; memcpy(altered, captured_words, sizeof altered);
    altered[7] ^= 256; d.bytecode = altered; pc = d.bytecode;
    captured_leaf(&f, &d, &pc); assert(pc == d.bytecode);
    free(fn); return 0;
}

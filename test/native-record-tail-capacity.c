/* AI-authored: run the VM's tail instruction or the actual profiled native
 * site from the same staged arguments and stack-capacity boundary. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <stdio.h>
#include NATIVE_EXECUTOR_C
#include NATIVE_TAIL_IDS_H

static BenderNativeExecutor emitted;
static BenderFunction *leaf, *outer_target;
static BenderFiber *observed_fiber;
static BenderFunction *collected_in;
static BenderNativeStep step_result;
static int entries, collections, native, tight, due;

static int finalize(void *data, size_t size) {
    (void)data;
    (void)size;
    if (observed_fiber) {
        assert(bender_vm.fiber == observed_fiber);
        BenderStackFrame *frame = bender_fiber_frame(observed_fiber);
        assert(frame->pc == frame->func->def->bytecode);
        collected_in = frame->func;
        collections++;
    }
    return 0;
}

static const BenderAbstractType observer = {
    .name = "test/native-record-tail-capacity",
    .gc = finalize,
};

static BenderNativeStep run_tail(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    assert(++entries == 1 && (**pc & 255) == JOP_TAILCALL);
    assert(bender_native_tail_return_ok(f));
    assert(f->stacktop == f->stackstart + 1);
    int replacement_top = f->frame + outer_target->def->slotcount + BENDER_FRAME_SIZE;
    int leaf_top = f->frame + leaf->def->slotcount + BENDER_FRAME_SIZE;
    if (outer_target != leaf) {
        assert(f->stacktop >= replacement_top);
        leaf_top += outer_target->def->slotcount + BENDER_FRAME_SIZE;
    }
    assert(f->stacktop < leaf_top && leaf_top <= 128);
    int capacity = tight ? f->stacktop : (outer_target == leaf ? leaf_top : 128);
    bender_fiber_setcapacity(f, capacity);
    observed_fiber = f;
    (void)bender_abstract(&observer, 1);
    bender_vm.next_collection = bender_vm.gc_interval + bender_vm.gc_major_live_blocks * 1024 - !due;
    step_result = native ? emitted(f, d, pc) : BENDER_NATIVE_VM;
    return step_result;
}

static BenderFunction *lookup(BenderTable *env, const char *name) {
    Bender value;
    assert(bender_resolve(env, bender_csymbol(name), &value));
    assert(bender_checktype(value, BENDER_FUNCTION));
    return bender_unwrap_function(value);
}

static void run_case(BenderFunction *caller, BenderFunction *step, const BenderNativeCode *code,
                     int tail_pc, Bender r) {
    static BenderNativeCode armed_code;
    static uint64_t mask;
    assert(tail_pc < 64 && bender_native_region_allowed(code, tail_pc));
    mask = UINT64_C(1) << tail_pc;
    armed_code = *code;
    armed_code.region_mask = &mask;
    emitted = code->execute;
    armed_code.execute = run_tail;
    assert(bender_native_register(step, &armed_code));
    Bender args[] = {bender_wrap_function(step), r, bender_wrap_integer(2)};
    BenderFiber *f = bender_fiber(caller, 64, 3, args);
    assert(f);
    bender_gcroot(bender_wrap_fiber(f));
    Bender key = bender_ckeywordv("value");
    assert(bender_record_native_put(r, key, bender_wrap_integer(0)));
    bender_collect();
    entries = collections = 0;
    collected_in = NULL;
    Bender out;
    assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    observed_fiber = NULL;
    if (collections != !!(tight || due))
        fprintf(stderr, "tail replacement: nested=%d native=%d tight=%d due=%d collections=%d\n",
                outer_target != leaf, native, tight, due, collections);
    assert(entries == 1 && collections == !!(tight || due));
    assert(collected_in == (tight ? leaf : due ? outer_target : NULL));
    assert(step_result == ((!native || tight || due) ? BENDER_NATIVE_VM : BENDER_NATIVE_FRAME));
    /* The leaf sums 2+1 through 2+8, then each caller adds one. */
    assert(bender_equals(out, bender_wrap_integer(53 + (outer_target != leaf))));
    Bender value;
    assert(bender_record_native_get(r, key, &value));
    assert(bender_equals(value, bender_wrap_integer(2)));
    step->def->native_code = NULL;
    bender_gcunroot(bender_wrap_fiber(f));
}

int main(int argc, char **argv) {
    assert(argc == 2);
    bender_init();
    bender_vm.quantum = 0;
    bender_vm.native_continuation = 1;
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    char current_file[1024];
    int length = snprintf(current_file, sizeof current_file, "(setdyn :current-file \"%s\")", argv[1]);
    assert(length > 0 && (size_t)length < sizeof current_file);
    assert(!bender_dostring(env, current_file, "native-record-tail-capacity", NULL));
    FILE *fp = fopen(argv[1], "rb");
    assert(fp);
    uint8_t text[4096];
    size_t n = fread(text, 1, sizeof text, fp);
    assert(feof(fp) && !ferror(fp));
    fclose(fp);
    nxr_bind_all();
    assert(!bender_dobytes(env, text, (int32_t)n, argv[1], NULL));
    leaf = lookup(env, "L/capacity-leaf");
    BenderFunction *nested = lookup(env, "L/capacity-nested");
    assert(bender_native_register(leaf, &LEAF_CODE));
    assert(bender_native_register(nested, &NESTED_CODE));
    BenderFunction *caller = lookup(env, "tail-caller");
    BenderFunction *steps[] = {lookup(env, "tail-leaf"), lookup(env, "tail-nested")};
    const BenderNativeCode *codes[] = {&TAIL_LEAF_CODE, &TAIL_NESTED_CODE};
    int pcs[] = {TAIL_LEAF_PC, TAIL_NESTED_PC};
    Bender r;
    assert(bender_pcall(lookup(env, "make-record"), 0, NULL, &r, NULL) == BENDER_SIGNAL_OK);
    bender_gcroot(r);
    for (int i = 0; i < 2; i++) {
        outer_target = i ? nested : leaf;
        for (native = 0; native <= 1; native++) {
            for (int scenario = 0; scenario < 3; scenario++) {
                tight = scenario == 0;
                due = scenario == 2;
                run_case(caller, steps[i], codes[i], pcs[i], r);
            }
        }
    }
    puts("record inline tail capacity: replacement growth, nested growth, spare room, and due GC match VM");
    bender_deinit();
    return 0;
}

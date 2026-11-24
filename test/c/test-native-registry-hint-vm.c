/* AI-authored VM-level registry hint regression; descriptors are process-live. */
#include <bender.h>
#include "state.h"
#include "native_registry_internal.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

static const uint32_t words[] = {JOP_NOOP, JOP_NOOP, JOP_NOOP, JOP_RETURN_NIL};
static const uint32_t other_words[] = {JOP_RETURN_NIL};
static const uint64_t mask[] = {15};
static int entries;
static BenderNativeStep execute(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    (void)f; (void)d; (void)pc; entries++; return BENDER_NATIVE_VM;
}
static const BenderNativeCode code = {.execute=execute, .words=words, .length=4, .slotcount=1, .region_mask=mask, .region_mask_words=1};
static const BenderNativeCode duplicate = {.execute=execute, .words=words, .length=4, .slotcount=1, .region_mask=mask, .region_mask_words=1};
static const BenderNativeCode other = {.execute=execute, .words=other_words, .length=1, .region_mask=mask, .region_mask_words=1};
static const BenderNativeCode noexec = {.words=words, .length=4};
static BenderFunction *make_fn(void) {
    BenderFuncDef *d = bender_funcdef_alloc();
    d->max_arity = 0;
    d->slotcount = 1;
    d->bytecode_length = 4;
    d->bytecode = bender_malloc(sizeof words);
    memcpy(d->bytecode, words, sizeof words);
    assert(!bender_verify(d));
    BenderFunction *f = bender_thunk(d);
    bender_gcroot(bender_wrap_function(f));
    return f;
}
static void run(BenderFunction *fn) {
    Bender out;
    BenderFiber *f = bender_fiber(fn, 64, 0, NULL);
    bender_gcroot(bender_wrap_fiber(f));
    assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    assert(bender_checktype(out, BENDER_NIL));
    bender_gcunroot(bender_wrap_fiber(f));
}
static uint64_t attempts(void) { return bender_native_stat(BENDER_NATIVE_STAT_ATTACH_ATTEMPTS); }
static void *publish(void *unused) { (void)unused; bender_native_registry_add(&code); return NULL; }
int main(int argc, char **argv) {
    assert(!bender_init());
    BenderFunction *fn = make_fn();
    if (argc > 1 && !strcmp(argv[1], "poison")) {
        bender_native_registry_test_near_wrap();
        bender_native_registry_add(&other);
        run(fn);
        assert(fn->def->native_attach_gen == UINT32_MAX && !fn->def->native_code);
        uint64_t before = attempts();
        bender_native_registry_add(&code);
        assert(bender_native_registry_snapshot(fn->def).poisoned);
        for (int i=0; i<100; ++i) run(fn);
        assert(attempts() == before && !fn->def->native_code);
        puts("PASS saturated cached miss remains unchanged after poison (pre-existing limitation)");
    } else if (argc > 1 && !strcmp(argv[1], "duplicate")) {
        bender_native_registry_add(&code); bender_native_registry_add(&duplicate);
        run(fn); uint64_t before = attempts();
        assert(before == 1 && !fn->def->native_code);
        for (int i=0; i<100; ++i) run(fn);
        assert(attempts() == before);
        puts("PASS duplicate ambiguity scan bounded");
    } else if (argc > 1 && !strcmp(argv[1], "capacity")) {
        for (int i=0; i<4097; ++i) bender_native_registry_add(&other);
        assert(bender_native_registry_snapshot(fn->def).poisoned);
        run(fn); uint64_t before = attempts();
        for (int i=0; i<100; ++i) run(fn);
        assert(attempts() == before);
        bender_native_registry_add(&other); run(fn);
        assert(attempts() == before+1);
        puts("PASS capacity poison and further refusal scan bounded per generation");
    } else {
        /* Explicit registration enables probing with an empty global registry. */
        assert(bender_native_register(fn, &code));
        fn->def->native_code = NULL;
        assert(!bender_native_register(fn, &other));
        bender_native_registry_add(NULL); bender_native_registry_add(&noexec);
        for (int i=0; i<100; ++i) run(fn);
        assert(attempts() == 0 && bender_native_registry_count() == 0);
        puts("PASS null/no-execute and explicit refusal, empty registry");
        bender_native_registry_add(&other);
        run(fn);
        assert(attempts() == 1 && !fn->def->native_code && !entries);
        for (int i=0; i<100; ++i) run(fn);
        assert(attempts() == 1);
        /* pthread join is the publication handoff; def remains owner-private. */
        uint32_t stale = bender_native_registry_generation_hint();
        pthread_t t; assert(!pthread_create(&t, NULL, publish, NULL));
        assert(!pthread_join(t, NULL));
        assert(stale != bender_native_registry_generation_hint());
        run(fn);
        assert(attempts() == 2 && fn->def->native_code == &code && entries > 0);
        puts("PASS interpreted miss, synchronized late publication, attach and native entry");
        int before = entries;
        fn->def->bytecode[1] = JOP_LOAD_NIL; /* valid but structurally different */
        bender_native_invalidate(); run(fn);
        assert(entries == before);
        fn->def->bytecode[1] = JOP_NOOP;
        bender_native_invalidate(); run(fn);
        assert(entries > before);
        puts("PASS local invalidation rejects changed structure and permits restored structure");
    }
    bender_deinit(); return 0;
}

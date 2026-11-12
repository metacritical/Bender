/* AI-authored private per-VM native leaf original lifetime regression.
 * Build against matching configured runtime/header, with native off and on.
 * Internal state access is test-only: root counts are part of this contract. */
#include <bender.h>
#include "state.h"
#include "gc.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>

static Bender key(int32_t argc, Bender *argv) {
    (void)argc; (void)argv;
    return bender_wrap_nil();
}

static Bender key2(int32_t argc, Bender *argv) {
    (void)argc; (void)argv;
    return bender_wrap_nil();
}

static Bender make_original(int n) {
    return bender_wrap_function(bender_thunk_delay(bender_wrap_integer(n)));
}

static void check_original(Bender original, int n) {
    Bender value;
    assert(bender_checktype(original, BENDER_FUNCTION));
    assert(BENDER_SIGNAL_OK == bender_pcall(bender_unwrap_function(original), 0, NULL, &value, NULL));
    assert(bender_unwrap_integer(value) == n);
}

static unsigned scoped_entries, scoped_success;
static Bender scoped_install(int32_t argc, Bender *argv) {
    (void)argc; (void)argv;
    assert(bender_vm.fiber && bender_vm.fiber->gc_owner);
    assert(!bender_vm.fiber->heap_strict);
    ++scoped_entries;
    Bender original=make_original(55);
    uint32_t owner=0; int mixed=0,old=0;
    int slab=bender_gc_page_info(bender_unwrap_function(original),&owner,&mixed,&old);
    printf("scoped-before fiber-owner=%u strict=%d original-slab=%d owner=%u mixed=%d isolated=%d roots=%zu\n",
      bender_vm.fiber->gc_owner,bender_vm.fiber->heap_strict,slab,owner,mixed,
      !!(bender_unwrap_function(original)->gc.flags&BENDER_MEM_ISOLATED),bender_vm.root_count);
    assert(bender_native_leaf_install(key2,original));
    ++scoped_success;
    slab=bender_gc_page_info(bender_vm.native_leaf_originals,&owner,&mixed,&old);
    printf("scoped-after table-slab=%d owner=%u mixed=%d isolated=%d roots=%zu\n",
      slab,owner,mixed,!!(bender_vm.native_leaf_originals->gc.flags&BENDER_MEM_ISOLATED),bender_vm.root_count);
    fflush(stdout);
    return bender_wrap_nil();
}

static void *worker(void *unused) {
    (void)unused;
    bender_init();
    assert(bender_checktype(bender_native_leaf_original(key), BENDER_NIL));
    Bender own = make_original(33);
    assert(bender_native_leaf_install(key, own));
    bender_collect();
    assert(bender_equals(own, bender_native_leaf_original(key)));
    check_original(bender_native_leaf_original(key), 33);
    bender_deinit();
    return NULL;
}

int main(void) {
    BenderVM *a = bender_vm_alloc(), *b = bender_vm_alloc();
    bender_init();
    assert(bender_checktype(bender_native_leaf_original(NULL), BENDER_NIL));
    assert(bender_checktype(bender_native_leaf_original(key), BENDER_NIL));
    size_t roots = bender_vm.root_count;
    assert(!bender_native_leaf_install(NULL, bender_wrap_nil()));
    assert(!bender_native_leaf_install(key, bender_wrap_cfunction(key)));
    assert(bender_vm.root_count == roots && !bender_vm.native_leaf_originals);
    Bender fa = make_original(11);
    BenderFiber strict = {0}, shared = {0};
    strict.heap_strict = 1;
    bender_vm.gc_alloc_ctx = &strict;
    assert(!bender_native_leaf_install(key, fa));
    assert(!bender_vm.native_leaf_originals && bender_vm.root_count == roots);
    bender_vm.gc_alloc_ctx = NULL;
    bender_unwrap_function(fa)->gc.flags |= BENDER_MEM_ISOLATED;
    assert(!bender_native_leaf_install(key, fa));
    assert(!bender_vm.native_leaf_originals && bender_vm.root_count == roots);
    bender_unwrap_function(fa)->gc.flags &= ~BENDER_MEM_ISOLATED;
    bender_vm.fiber = &strict;
    bender_vm.gc_alloc_ctx = &shared; /* Effective allocation context wins. */
    assert(bender_native_leaf_install(key, fa));
    bender_vm.fiber = NULL;
    bender_vm.gc_alloc_ctx = NULL;
    assert(bender_vm.root_count == roots + 1);
    assert(bender_native_leaf_install(key, fa));
    assert(bender_vm.root_count == roots + 1);
    Bender different = make_original(99);
    assert(!bender_native_leaf_install(key, different));
    assert(bender_vm.root_count == roots + 1);
    /* New second key refusal cannot mutate count/previous authority. */
    BenderCFunction second_key = key2;
    int32_t entries = bender_vm.native_leaf_originals->count;
    bender_vm.gc_alloc_ctx = &strict;
    assert(!bender_native_leaf_install(second_key, fa));
    assert(bender_native_leaf_install(key, fa)); /* mutation-free idempotence */
    bender_vm.gc_alloc_ctx = NULL;
    assert(bender_vm.native_leaf_originals->count == entries);
    assert(bender_checktype(bender_native_leaf_original(second_key), BENDER_NIL));
    assert(bender_vm.root_count == roots + 1);
    bender_collect(); /* No env, table, or external GC root retains fa. */
    assert(bender_equals(fa, bender_native_leaf_original(key)));
    check_original(bender_native_leaf_original(key), 11);
    bender_vm_save(a);

    bender_init(); /* Fresh second heap on the SAME OS thread. */
    assert(bender_checktype(bender_native_leaf_original(key), BENDER_NIL));
    Bender fb = make_original(22);
    assert(bender_native_leaf_install(key, fb));
    bender_collect();
    assert(bender_equals(fb, bender_native_leaf_original(key)));
    check_original(bender_native_leaf_original(key), 22);
    bender_vm_save(b);
    bender_vm_load(a);
    bender_collect();
    assert(bender_equals(fa, bender_native_leaf_original(key)));
    check_original(bender_native_leaf_original(key), 11);
    bender_vm_save(a);
    bender_vm_load(b);
    bender_collect();
    assert(bender_equals(fb, bender_native_leaf_original(key)));
    check_original(bender_native_leaf_original(key), 22);
    bender_deinit();
    bender_vm_load(a);
    bender_collect();
    assert(bender_equals(fa, bender_native_leaf_original(key)));
    check_original(bender_native_leaf_original(key), 11);
    pthread_t thread;
    assert(!pthread_create(&thread, NULL, worker, NULL));
    assert(!pthread_join(thread, NULL));
    assert(bender_equals(fa, bender_native_leaf_original(key)));
    bender_deinit();
    bender_init();
    assert(!bender_vm.native_leaf_originals);
    assert(bender_checktype(bender_native_leaf_original(key), BENDER_NIL));
    Bender fresh = make_original(44);
    assert(bender_native_leaf_install(key, fresh));
    bender_collect();
    check_original(bender_native_leaf_original(key), 44);
    bender_deinit();
    bender_vm_free(a); bender_vm_free(b);
    bender_init();
    BenderTable *env=bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    bender_def(env,"scope-install",bender_wrap_cfunction(scoped_install),NULL);
    Bender out;
    const char *script="(do (def gate (ev/thread-chan 2)) "
      "(def p (proc/spawn-local (fn [] (scope-install) (ev/give gate :ready) (proc/recv)))) "
      "(assert (= :ready (ev/take gate))) (gccollect) (proc/kill p :done) :settled)";
    assert(BENDER_SIGNAL_OK==bender_dostring(env,script,"leaf-scope",&out));
    assert(bender_equals(out,bender_ckeywordv("settled")));
    assert(scoped_entries==1 && scoped_success==1);
    bender_collect();
    check_original(bender_native_leaf_original(key2),55);
    bender_deinit();
    puts("native leaf originals: context/worker/GC/idempotence/scoped-owner passed");
    return 0;
}

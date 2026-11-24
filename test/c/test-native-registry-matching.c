/* AI-authored matching, late ambiguity, and generation-wrap registry tests. */
#include <bender.h>
#include "native_registry_internal.h"
#include <assert.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint32_t words[] = { JOP_RETURN_NIL };
static const uint64_t mask[] = { 1 };
static BenderNativeStep never_run(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    (void)f; (void)d; (void)pc; return BENDER_NATIVE_VM;
}
static const BenderNativeCode first = {
    .execute = never_run, .words = words, .length = 1,
    .region_mask = mask, .region_mask_words = 1
};
static const BenderNativeCode duplicate = {
    .execute = never_run, .words = words, .length = 1,
    .region_mask = mask, .region_mask_words = 1
};
static BenderFuncDef def = { .bytecode = words, .bytecode_length = 1 };
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static int ready, published;

enum { READERS = 4, AFTER = 2000 };
static void check(BenderNativeRegistrySnapshot s) {
    assert(!s.poisoned);
    if (s.generation == 1) assert(s.unique == &first && !s.ambiguous);
    else {
        assert(s.generation == 2);
        assert(!s.unique && s.ambiguous);
    }
}
static void *reader(void *unused) {
    (void)unused;
    check(bender_native_registry_snapshot(&def));
    pthread_mutex_lock(&mutex);
    ready++;
    pthread_cond_broadcast(&cv);
    pthread_mutex_unlock(&mutex);
    int done = 0;
    while (!done) {
        check(bender_native_registry_snapshot(&def));
        const BenderNativeCode *found = bender_native_unique_lookup(&def);
        assert(!found || found == &first);
        pthread_mutex_lock(&mutex);
        done = published;
        pthread_mutex_unlock(&mutex);
    }
    for (int i = 0; i < AFTER; i++) {
        BenderNativeRegistrySnapshot s = bender_native_registry_snapshot(&def);
        assert(s.generation == 2 && !s.poisoned && s.ambiguous && !s.unique);
        assert(!bender_native_unique_lookup(&def));
    }
    return NULL;
}
int main(int argc, char **argv) {
    assert(bender_native_matches(&def, &first));
    BenderFunction function = {0};
    function.def = &def;
    /* Explicit structural selection is independent of registry publication. */
    assert(bender_native_register(&function, &first));
    assert(def.native_code == &first);
    if (argc > 1 && !strcmp(argv[1], "wrap")) {
        def.native_code = &first;
        bender_native_registry_test_near_wrap();
        assert(bender_native_registry_generation() == UINT32_MAX - 1);
        bender_native_registry_add(&first);
        BenderNativeRegistrySnapshot s = bender_native_registry_snapshot(&def);
        assert(s.generation == UINT32_MAX && !s.poisoned && s.unique == &first && !s.ambiguous);
        assert(bender_native_registry_count() == 1);
        bender_native_registry_add(&duplicate);
        s = bender_native_registry_snapshot(&def);
        assert(s.generation == UINT32_MAX && s.poisoned && !s.unique && !s.ambiguous);
        assert(bender_native_registry_count() == 1);
        bender_native_registry_add(&duplicate);
        s = bender_native_registry_snapshot(&def);
        assert(s.generation == UINT32_MAX && s.poisoned && !s.unique && !s.ambiguous);
        assert(bender_native_registry_count() == 1);
        assert(bender_native_register(&function, &first));
        assert(bender_native_try_attach(&def));
        assert(def.native_attach_gen == UINT32_MAX);
        puts("registry wrap test passed");
        return 0;
    }
    def.native_code = &first;
    bender_native_registry_add(&first);
    BenderNativeRegistrySnapshot initial = bender_native_registry_snapshot(&def);
    assert(initial.generation == 1 && initial.unique == &first && !initial.ambiguous && !initial.poisoned);
    pthread_t threads[READERS];
    for (int i = 0; i < READERS; i++) assert(!pthread_create(&threads[i], NULL, reader, NULL));
    pthread_mutex_lock(&mutex);
    while (ready != READERS) pthread_cond_wait(&cv, &mutex);
    pthread_mutex_unlock(&mutex);
    bender_native_registry_add(&duplicate);
    pthread_mutex_lock(&mutex);
    published = 1;
    pthread_mutex_unlock(&mutex);
    for (int i = 0; i < READERS; i++) assert(!pthread_join(threads[i], NULL));
    assert(bender_native_register(&function, &first));
    assert(bender_native_try_attach(&def));
    assert(def.native_attach_gen == bender_native_registry_generation());
    puts("registry matching race passed");
    return 0;
}

/* AI-authored: synchronized publication and skip-only hint regression. */
#include <bender.h>
#include "native_registry_internal.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>

static BenderNativeStep no_execute(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    (void)f; (void)d; (void)pc; return BENDER_NATIVE_VM;
}
static const BenderNativeCode code = { .execute = no_execute };
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static int stage;
static void *writer(void *p) {
    (void)p;
    pthread_mutex_lock(&lock);
    while (!stage) pthread_cond_wait(&cv, &lock);
    pthread_mutex_unlock(&lock);
    bender_native_registry_add(&code);
    pthread_mutex_lock(&lock);
    stage = 2;
    pthread_cond_signal(&cv);
    pthread_mutex_unlock(&lock);
    return NULL;
}
int main(void) {
    pthread_t thread;
    assert(bender_native_registry_generation_hint() == 0);
    bender_native_registry_add(NULL);
    assert(bender_native_registry_generation_hint() == 0);
    assert(!pthread_create(&thread, NULL, writer, NULL));
    uint32_t stale = bender_native_registry_generation_hint();
    pthread_mutex_lock(&lock);
    stage = 1;
    pthread_cond_signal(&cv);
    while (stage != 2) pthread_cond_wait(&cv, &lock);
    pthread_mutex_unlock(&lock);
    assert(stale == 0);
    assert(bender_native_registry_generation_hint() == 1);
    assert(stale != bender_native_registry_generation());
    assert(bender_native_registry_count() == 1);
    assert(!pthread_join(thread, NULL));
    bender_native_registry_add(&code);
    assert(bender_native_registry_generation_hint() == 2);
    assert(bender_native_registry_generation() == 2);
    puts("registry hint publication passed");
    return 0;
}

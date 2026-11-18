/* AI-authored standalone lifecycle checks for static, root-free sidecars.
 * No callback is executed and no GC object is retained in test metadata. */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include <bender.h>
#include <bender-native-private.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#if !defined(_WIN32)
#include <pthread.h>
#endif

static BenderNativeStep lifecycle_public(BenderFiber *f,BenderFuncDef *d,uint32_t **pc) {
    (void)f; (void)d; (void)pc;
    assert(!"lifecycle metadata callback must not execute");
    return BENDER_NATIVE_VM;
}
static BenderNativeStep lifecycle_private(BenderFiber *f,BenderFuncDef *d,uint32_t **pc,
                                          BenderNativePrivateContext *ctx) {
    (void)f; (void)d; (void)pc; (void)ctx;
    assert(!"lifecycle metadata callback must not execute");
    return BENDER_NATIVE_VM;
}
static const uint32_t lifecycle_words[]={
    JOP_ADD | (2u<<8) | (1u<<24), JOP_RETURN | (2u<<8)
};
static const uint64_t lifecycle_regions[]={UINT64_C(3)};
static const BenderNativeCode lifecycle_code={
    lifecycle_public,lifecycle_words,NULL,lifecycle_regions,2,3,2,2,2,0,0,1
};
static const BenderNativeCode lifecycle_other_code={
    lifecycle_public,lifecycle_words,NULL,lifecycle_regions,2,3,2,2,2,0,0,1
};
#define LIFECYCLE_SPEC(codeptr) { BENDER_NATIVE_PRIVATE_ABI_VERSION, \
    sizeof(BenderNativePrivateSpec), codeptr, lifecycle_private, \
    BENDER_NATIVE_PRIVATE_LEAF,0,0,0,0,1,{0,1},2 }
static const BenderNativePrivateSpec lifecycle_spec=LIFECYCLE_SPEC(&lifecycle_code);
static const BenderNativePrivateSpec lifecycle_conflict=LIFECYCLE_SPEC(&lifecycle_code);
static const BenderNativePrivateSpec lifecycle_other=LIFECYCLE_SPEC(&lifecycle_other_code);
#undef LIFECYCLE_SPEC

static void lifecycle_environment(const char *value) {
#if defined(_WIN32)
    assert(!_putenv_s("BENDER_NATIVE_PRIVATE_CALLS",value));
#else
    assert(!setenv("BENDER_NATIVE_PRIVATE_CALLS",value,1));
#endif
}
#if defined(BENDER_NATIVE_EXECUTORS)
#define LIFECYCLE_ENABLED 1
#else
#define LIFECYCLE_ENABLED 0
#endif

#if !defined(_WIN32)
static void *lifecycle_thread(void *unused) {
    (void)unused;
    bender_init();
    assert(bender_native_private_enabled()==LIFECYCLE_ENABLED);
    /* The main thread has poisoned this exact descriptor. A fresh TLS
     * registry still accepts the immutable original spec. */
    assert(bender_native_private_register(&lifecycle_spec)==LIFECYCLE_ENABLED);
    assert(bender_native_private_register(&lifecycle_spec)==LIFECYCLE_ENABLED);
    bender_deinit();
    return NULL;
}
#endif

int main(void) {
    lifecycle_environment("1"); bender_init();
    assert(bender_native_private_enabled()==LIFECYCLE_ENABLED);
    assert(bender_native_private_register(&lifecycle_spec)==LIFECYCLE_ENABLED);
    assert(bender_native_private_register(&lifecycle_spec)==LIFECYCLE_ENABLED);
    bender_native_private_set_enabled(0); assert(!bender_native_private_enabled());
    bender_native_private_set_enabled(1);
    assert(bender_native_private_enabled()==LIFECYCLE_ENABLED);
    bender_deinit();

    lifecycle_environment("0"); bender_init();
    assert(!bender_native_private_enabled());
    assert(bender_native_private_register(&lifecycle_spec)==LIFECYCLE_ENABLED);
    /* Configuration initialization never erases the lifetime registry. */
    const char *invalid[]={"", "junk", "-1", "01", "1x", "2"};
    for (size_t i=0;i<sizeof invalid/sizeof *invalid;i++) {
        lifecycle_environment(invalid[i]); bender_native_private_init();
        assert(!bender_native_private_enabled());
        assert(bender_native_private_register(&lifecycle_spec)==LIFECYCLE_ENABLED);
    }
    lifecycle_environment("1"); bender_native_private_init();
    assert(bender_native_private_enabled()==LIFECYCLE_ENABLED);
    assert(!bender_native_private_register(&lifecycle_conflict));
    assert(!bender_native_private_register(&lifecycle_spec));
    assert(bender_native_private_register(&lifecycle_other)==LIFECYCLE_ENABLED);
    bender_deinit();

    lifecycle_environment("1"); bender_init();
    assert(bender_native_private_enabled()==LIFECYCLE_ENABLED);
    assert(!bender_native_private_register(&lifecycle_spec));
    assert(!bender_native_private_register(&lifecycle_conflict));
    assert(bender_native_private_register(&lifecycle_other)==LIFECYCLE_ENABLED);
    bender_deinit();
#if !defined(_WIN32)
    /* No main-thread VM is active during worker init/deinit, so this probes
     * TLS state isolation without introducing concurrent collector activity. */
    pthread_t thread;
    assert(!pthread_create(&thread,NULL,lifecycle_thread,NULL));
    assert(!pthread_join(thread,NULL));
    bender_init();
    assert(!bender_native_private_register(&lifecycle_spec));
    assert(bender_native_private_register(&lifecycle_other)==LIFECYCLE_ENABLED);
    bender_deinit();
#endif
    puts("private-call static sidecar lifecycle passed");
    return 0;
}

/* AI-authored ABI test, built once directly linked and once using dlopen. */
#include "demo.h"
#include <assert.h>
#include <dlfcn.h>
#include <stdio.h>
#ifdef LOAD_AT_RUNTIME
#define BIND(name) __typeof__(&name) call_##name = (__typeof__(&name))dlsym(image, #name); assert(call_##name)
#else
#define BIND(name) __typeof__(&name) call_##name = &name
#endif

int main(int argc, char **argv) {
    assert(argc == 3);
    bender_init();
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    void *image = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!image) fprintf(stderr, "%s\n", dlerror());
    assert(image);
    assert(!dlsym(image, "bender_demo_new"));
    assert(!dlsym(image, "bender_units_call"));
    BIND(bender_demo_open);
    BIND(bender_demo_close);
    BIND(bender_demo_call_common_twice);
    BIND(bender_demo_call_app_start);
    BenderBuildConfig config = bender_config_current();
    assert(!call_bender_demo_open(env, 2, config));
    config.bits ^= 1;
    assert(!call_bender_demo_open(env, 1, config));
    bender_demo_handle *handle = call_bender_demo_open(env, BENDER_WPO_DEMO_ABI_VERSION,
                                                       bender_config_current());
    assert(handle);
    Bender out = bender_wrap_integer(17);
    assert(call_bender_demo_call_common_twice(handle, 0, NULL, &out));
    assert(bender_equals(out, bender_wrap_integer(17)));
    bender_collect();
    Bender value = bender_wrap_integer(21);
    assert(!call_bender_demo_call_common_twice(handle, 1, &value, &out));
    assert(bender_equals(out, bender_wrap_integer(42)));
    void *second = dlopen(argv[2], RTLD_NOW | RTLD_LOCAL);
    assert(second);
    __typeof__(&bender_demo_call_common_twice) foreign =
        (__typeof__(&bender_demo_call_common_twice))dlsym(second, "bender_demo_call_common_twice");
    assert(foreign && foreign != call_bender_demo_call_common_twice);
    assert(foreign(handle, 1, &value, &out));
    assert(!dlclose(second));
    value = bender_cstringv("sum");
    assert(!call_bender_demo_call_app_start(handle, 1, &value, &out));
    call_bender_demo_close(handle);
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
    assert(!dlclose(image));
    return 0;
}

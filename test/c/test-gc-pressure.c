/* AI-authored C1a independent legacy-delta oracle regression. */
#include "../../src/core/bender-features.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include PRESSURE_AMALGAMATION
static int do_reenter, finalized;
static int finalizer(void *p, size_t n) {
    (void)p; (void)n;
    if (do_reenter) {
        do_reenter = 0;
        size_t before = bender_vm.next_collection;
        uint64_t object = bender_vm.pressure_category[BENDER_PRESSURE_OBJECT];
        uint64_t total = bender_vm.pressure_bytes;
        /* Weak arrays use the slow GC allocation path, with no backing cells. */
        BenderArray *allocated = bender_array_weak(0);
        assert(allocated);
        assert(bender_vm.pressure_category[BENDER_PRESSURE_OBJECT] - object == sizeof(BenderArray));
        assert(bender_vm.next_collection - before == sizeof(BenderArray));
        assert(bender_vm.pressure_bytes - total == sizeof(BenderArray));
        assert(bender_vm.pressure_modulo == bender_vm.next_collection);
        bender_pressure_check("finalizer-allocation");
        bender_vm.gc_suspend++;
        bender_collect(); /* safe suspended reentry during sweep */
        bender_vm.gc_suspend--;
        finalized++;
    }
    return 0;
}
static const BenderAbstractType type = {"test/pressure", finalizer, NULL, BENDER_ATEND_GCMARK};
static uint64_t sum;
#define STEP(expr) do { size_t before = bender_vm.next_collection; expr; \
    sum += (size_t)(bender_vm.next_collection - before); \
    assert(bender_vm.pressure_bytes == sum); \
    assert(bender_vm.pressure_modulo == bender_vm.next_collection); } while (0)
static void workload(void) {
    sum = bender_vm.next_collection;
    BenderArray *a;
    STEP(a = bender_array(BENDER_ARRAY_INLINE_MAX + 3)); /* separate storage */
    STEP(bender_array_ensure(a, 100, 2));
    Bender values8[8] = {0};
    /* AI-authored: an inline small array, then its first spill. */
    STEP(a = bender_array_n(values8, 8));
    STEP(bender_array_ensure(a, 100, 1));
#ifdef BENDER_EXPERIMENTAL_ARRAY_INLINE8
    STEP(a = bender_array_vm8(values8));
    STEP(bender_array_ensure(a, 100, 1));
#endif
    STEP(bender_buffer(20));
    STEP(bender_string((const uint8_t *)"pressure", 8));
    STEP(bender_table(16));
    STEP(bender_abstract(&type, 31));
    void *threaded;
    STEP(threaded = bender_abstract_begin_threaded(&type, 29));
    bender_abstract_end_threaded(threaded);
    BenderFunction *fn;
    BenderFuncDef *def;
    STEP(def = bender_funcdef_alloc());
    def->bytecode = bender_malloc(sizeof(uint32_t));
    def->bytecode[0] = JOP_RETURN_NIL;
    def->bytecode_length = 1; def->slotcount = 2;
    STEP(fn = bender_thunk(def));
    BenderFiber *f;
    STEP(f = bender_fiber(fn, 64, 0, NULL));
    STEP(bender_fiber_setcapacity(f, 256));
    BenderFuncEnv env;
    memset(&env, 0, sizeof(env));
    env.length = 2; env.offset = BENDER_FRAME_SIZE; env.as.fiber = f;
    f->stacktop = BENDER_FRAME_SIZE + 2;
    bender_stack_frame(f->data + BENDER_FRAME_SIZE)->func = fn;
    STEP(bender_env_detach(&env));
    bender_free(env.as.values);
    STEP(bender_gcpressure(123));
    bender_pressure_check("test");
}
static void *second_vm(void *arg) {
    (void)arg;
    assert(!bender_init());
    bender_gcpressure(333);
    assert(bender_vm.pressure_category[BENDER_PRESSURE_EXPLICIT] == 333);
    bender_pressure_check("second-vm");
    bender_deinit();
    return NULL;
}
int main(void) {
    setenv("BENDER_GC_PRESSURE_ORACLE", "1", 1);
    for (int i = 0; i < 2; i++) {
        assert(!bender_init());
        workload();
        for (unsigned c = 0; c < 5; c++) assert(bender_vm.pressure_category[c] > 0);
        assert(!bender_vm.pressure_category[5]); /* no external-payload-only charge exists */
        assert(!bender_vm.pressure_category[6]);
        uint64_t threshold;
        assert(pressure_due(100, 2, 102, 0, &threshold) == 1);
        assert(pressure_due(100, 1, 102, 0, &threshold) == 0);
        assert(pressure_due(UINT64_MAX, 1, UINT64_MAX, 0, &threshold) == -1);
        assert(pressure_due(UINT64_MAX, 0, UINT64_MAX, 0, &threshold) == 1);
        assert(pressure_due(UINT64_MAX - 1, 0, UINT64_MAX, 0, &threshold) == 0);
        assert(pressure_due(UINT64_MAX, 0, UINT64_MAX, 1, &threshold) == -1);
        assert(pressure_due(UINT64_MAX, 0, 0, UINT64_MAX, &threshold) == -1);
        bender_vm.gc_interval = 1;
        bender_pressure_safe("test-epoch");
        assert(bender_vm.pressure_epoch_seen);
        bender_vm.gc_interval = 0x400000;
        uint64_t saved = bender_vm.pressure_bytes;
        pthread_t thread;
        assert(!pthread_create(&thread, NULL, second_vm, NULL));
        assert(!pthread_join(thread, NULL));
        assert(bender_vm.pressure_bytes == saved);
        do_reenter = 1;
        size_t before = bender_vm.next_collection;
        bender_vm.gc_suspend++;
        bender_collect();
        assert(bender_vm.next_collection == before);
        assert(bender_vm.pressure_bytes == before);
        bender_vm.gc_suspend--;
        bender_collect();
        assert(finalized == i + 1);
        assert(!bender_vm.next_collection);
        assert(!bender_vm.pressure_bytes && !bender_vm.pressure_modulo);
        assert(!bender_vm.pressure_category[BENDER_PRESSURE_OBJECT]);
        /* Synthetic completed nested reset epoch: whole-collector reentry from
         * finalizers is not claimed safe by this instrumentation test. */
        bender_gcpressure(17);
        bender_vm.next_collection = 0;
        bender_pressure_reset();
        bender_gcpressure(23);
        bender_pressure_check("synthetic-inner-reset");
        assert(bender_vm.pressure_bytes == 23);
        bender_vm.next_collection = 0;
        bender_pressure_reset();
        /* Exercise the safe-point saturation override as well as the pure
         * tri-state arithmetic above, without triggering a collection. */
        bender_vm.gc_interval = 100;
        bender_vm.gc_major_live_blocks = 0;
        bender_vm.pressure_category[BENDER_PRESSURE_OBJECT] = 99;
        bender_pressure_safe("not-due");
        assert(!bender_vm.pressure_epoch_seen);
        bender_vm.pressure_category[BENDER_PRESSURE_OBJECT] = 100;
        bender_pressure_safe("due");
        assert(bender_vm.pressure_epoch_seen);
        bender_vm.pressure_epoch_seen = 0;
        bender_vm.pressure_category[BENDER_PRESSURE_OBJECT] = 99;
        bender_vm.pressure_category_saturated = 1u << BENDER_PRESSURE_OBJECT;
        bender_pressure_safe("indeterminate");
        assert(bender_vm.pressure_epoch_seen);
        bender_pressure_reset();
        bender_gcpressure(SIZE_MAX);
        bender_gcpressure(9);
        assert(bender_vm.pressure_modulo == bender_vm.next_collection);
        bender_pressure_check("overflow");
        assert(bender_vm.pressure_saturated);
        bender_collect();
        bender_deinit();
    }
    puts("pressure oracle passed (including reinit and saturation)");
    return 0;
}

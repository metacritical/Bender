/* AI-authored lifecycle model tests; does not exercise native admission. */
#include "../src/core/native_provenance_model.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int fail_alloc;
static void *test_alloc(size_t n) { return fail_alloc ? NULL : malloc(n); }
static void test_free(void *p) { free(p); }
typedef struct { BenderProvHeap *heap; int state; } Snapshot;

int main(void) {
    int a = 0, b = 0, copy, desc = 0, desc2 = 0;
    Snapshot vm, saved_a, saved_b;
    fail_alloc = 1;
    assert(!bender_prov_create(test_alloc, test_free, 3));
    fail_alloc = 0;
    vm = (Snapshot){bender_prov_create(test_alloc, test_free, 3), 10};
    assert(vm.heap && bender_prov_allocate_def(vm.heap, &a));
    assert(bender_prov_register(vm.heap, &a, &desc, BENDER_PROV_EXPLICIT));
    saved_a = vm;
    vm = (Snapshot){bender_prov_create(test_alloc, test_free, 3), 20};
    assert(vm.heap && bender_prov_allocate_def(vm.heap, &b));
    assert(!bender_prov_authorized(vm.heap, &a, &desc, BENDER_PROV_EXPLICIT));
    assert(bender_prov_register(vm.heap, &b, &desc2, BENDER_PROV_DERIVED));
    saved_b = vm;
    vm = saved_a;
    assert(vm.state == 10 && bender_prov_authorized(vm.heap, &a, &desc, BENDER_PROV_EXPLICIT));
    vm.state = 11; saved_a = vm;
    vm = saved_b; bender_prov_destroy(vm.heap);
    vm = saved_a;
    assert(vm.state == 11 && bender_prov_authorized(vm.heap, &a, &desc, BENDER_PROV_EXPLICIT));
    assert(bender_prov_allocate_def(vm.heap, &b));
    assert(bender_prov_register(vm.heap, &b, &desc2, BENDER_PROV_DERIVED));
    bender_prov_invalidate(vm.heap);
    assert(!bender_prov_authorized(vm.heap, &a, &desc, BENDER_PROV_EXPLICIT));
    assert(!bender_prov_authorized(vm.heap, &b, &desc2, BENDER_PROV_DERIVED));
    assert(bender_prov_register(vm.heap, &a, &desc, BENDER_PROV_EXPLICIT));
    assert(bender_prov_authorized(vm.heap, &a, &desc, BENDER_PROV_EXPLICIT));
    assert(!bender_prov_register(vm.heap, &a, NULL, BENDER_PROV_EXPLICIT));
    assert(!bender_prov_authorized(vm.heap, &a, &desc, BENDER_PROV_EXPLICIT));
    /* Raw data copy/marshal cannot create the private key record. */
    memcpy(&copy, &a, sizeof(copy));
    assert(!bender_prov_authorized(vm.heap, &copy, &desc, BENDER_PROV_EXPLICIT));
    assert(bender_prov_register(vm.heap, &a, &desc, BENDER_PROV_EXPLICIT));
    assert(bender_prov_authorized(vm.heap, &a, &desc, BENDER_PROV_EXPLICIT));
    fail_alloc = 1;
    assert(!bender_prov_allocate_def(vm.heap, &a));
    fail_alloc = 0;
    assert(!bender_prov_authorized(vm.heap, &a, &desc, BENDER_PROV_EXPLICIT));
    assert(bender_prov_allocate_def(vm.heap, &a));
    assert(bender_prov_register(vm.heap, &a, &desc, BENDER_PROV_EXPLICIT));
    assert(!bender_prov_allocate_def(vm.heap, &copy));
    assert(!bender_prov_authorized(vm.heap, &a, &desc, BENDER_PROV_EXPLICIT));
    bender_prov_destroy(vm.heap);
    vm.heap = bender_prov_create(test_alloc, test_free, 1);
    assert(vm.heap && bender_prov_allocate_def(vm.heap, &a));
    assert(bender_prov_register(vm.heap, &a, &desc, BENDER_PROV_EXPLICIT));
    bender_prov_invalidate(vm.heap);
    assert(bender_prov_register(vm.heap, &a, &desc, BENDER_PROV_EXPLICIT));
    bender_prov_invalidate(vm.heap);
    assert(!bender_prov_authorized(vm.heap, &a, &desc, BENDER_PROV_EXPLICIT));
    assert(!bender_prov_register(vm.heap, &a, &desc, BENDER_PROV_EXPLICIT));
    bender_prov_destroy(vm.heap);
    puts("provenance model: ok");
    return 0;
}

/* AI-authored actual-source ensure contract tests. Watched allocator never
 * executes a zero/giant resize. Test-only OOM escape preserves fatal semantics
 * outside this harness; all hooks disarmed before VM/GC cleanup. */
#include "../../src/core/bender-features.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <setjmp.h>
static void *watched;
static size_t observed;
static int allocator_calls,hook_mode,oom_seen;
static jmp_buf allocator_escape,oom_escape;
static void *test_realloc(void *ptr,size_t bytes) {
    if(watched && ptr==watched) {
        allocator_calls++; observed=bytes;
        if(hook_mode==1) longjmp(allocator_escape,1);
        if(hook_mode==2) return NULL;
    }
    return realloc(ptr,bytes);
}
#define bender_realloc(P,N) test_realloc((P),(N))
#define BENDER_OUT_OF_MEMORY do { oom_seen++; longjmp(oom_escape,1); } while(0)
#include ARRAY_ENSURE_AMALGAMATION

static int callbacks;
static void tostring_hook(void *p,BenderBuffer *b){(void)p;(void)b;callbacks++;}
static int32_t hash_hook(void *p,size_t n){(void)p;(void)n;callbacks++;return 3;}
static const BenderAbstractType sentinel_type={.name="array-ensure-no-callback",.tostring=tostring_hook,.hash=hash_hook};
static Bender sentinel;
/* Independently measure the REAL error construction, without substituting
 * panic or suppressing its allocation. gcalloc does not collect mid-call. */
static size_t error_charge(const char *message) {
    size_t before=bender_vm.next_collection;
    BenderTryState state;BenderSignal signal=bender_try(&state);
    if(!signal) bender_panic(message);
    bender_restore(&state);
    assert(signal==BENDER_SIGNAL_ERROR);
    assert(!strcmp((const char *)bender_unwrap_string(state.payload),message));
    return bender_vm.next_collection-before;
}
static BenderArray *fresh(void) {
    BenderArray *a=bender_array_n(&sentinel,1);
    bender_gcroot(bender_wrap_array(a));return a;
}
/* AI-authored (G1 Step 5.4): the collection in each check may tenure the
 * array and log it; those generational header bits are the collector's. */
#define ENSURE_GC_OWNED (BENDER_MEM_OLD|BENDER_MEM_REMEMBERED|BENDER_MEM_AGED)
static void unchanged(BenderArray *a,Bender *data,int32_t capacity,size_t pressure,uint32_t flags) {
    assert(!watched && a->data==data && a->count==1 && a->capacity==capacity &&
           (a->gc.flags&~ENSURE_GC_OWNED)==(flags&~ENSURE_GC_OWNED));
    assert(bender_vm.next_collection==pressure && bender_equals(a->data[0],sentinel));
    assert(callbacks==0);
    bender_collect();assert(bender_equals(a->data[0],sentinel));
}
static void rejected(int32_t growth,int public_binding) {
    BenderArray *a=fresh(); Bender *data=a->data;
    size_t panic_bytes=error_charge("expected positive integer growth");
    size_t pressure=bender_vm.next_collection,shadows=bender_vm.shadow_count;
    uint32_t flags=a->gc.flags;
    allocator_calls=0;hook_mode=1;watched=data;
    BenderTryState state; BenderSignal signal=bender_try(&state);
    if(!signal) {
        /* On original source the allocator escape catches the unsafe request,
         * then marks the expected validation contract as FAIL without resize. */
        if(!setjmp(allocator_escape)) {
            if(public_binding) {Bender argv[]={bender_wrap_array(a),bender_wrap_integer(2),bender_wrap_integer(growth)};cfun_array_ensure(3,argv);}
            else bender_array_ensure(a,2,growth);
        }
    }
    watched=NULL;hook_mode=0;bender_restore(&state);
    if(allocator_calls) fprintf(stderr,"FAIL invalid growth=%d public=%d reached allocator bytes=%zu (intercepted before resize)\n",growth,public_binding,observed);
    assert(allocator_calls==0 && signal==BENDER_SIGNAL_ERROR);
    assert(!strcmp((const char *)bender_unwrap_string(state.payload),"expected positive integer growth"));
    assert(bender_vm.shadow_count==shadows);
    unchanged(a,data,1,pressure+panic_bytes,flags);
    bender_gcunroot(bender_wrap_array(a));
}
static void noops(void) {
    BenderArray *a=fresh();Bender *data=a->data;uint32_t flags=a->gc.flags;
    for(int g=0;g<3;g++) {
        int32_t growth=(int32_t[]){0,-1,INT32_MIN}[g];
        size_t pressure=bender_vm.next_collection;allocator_calls=0;watched=data;hook_mode=1;
        bender_array_ensure(a,1,growth);bender_array_ensure(a,0,growth);bender_array_ensure(a,-1,growth);
        Bender argv[]={bender_wrap_array(a),bender_wrap_integer(1),bender_wrap_integer(growth)};
        assert(bender_equals(cfun_array_ensure(3,argv),argv[0]));
        watched=NULL;hook_mode=0;assert(!allocator_calls);unchanged(a,data,1,pressure,flags);
    }
    /* Existing wrapper rejects nonpositive request even if C ensure no-ops. */
    for(int n=0;n>=-1;n--) {
        size_t panic_bytes=error_charge("expected positive integer");
        size_t pressure=bender_vm.next_collection;BenderTryState state;BenderSignal signal=bender_try(&state);
        if(!signal){Bender argv[]={bender_wrap_array(a),bender_wrap_integer(n),bender_wrap_integer(0)};cfun_array_ensure(3,argv);}
        bender_restore(&state);assert(signal==BENDER_SIGNAL_ERROR);unchanged(a,data,1,pressure+panic_bytes,flags);
    }
    bender_gcunroot(bender_wrap_array(a));
}
static void positive(void) {
    for(int growth=1;growth<=2;growth++) {
        BenderArray *a=fresh();size_t pressure=bender_vm.next_collection;
        bender_array_ensure(a,2,growth);
        assert(a->capacity==2*growth && a->count==1 && bender_equals(a->data[0],sentinel));
        assert(bender_vm.next_collection==pressure+(size_t)(2*growth-1)*sizeof(Bender));
        bender_array_push(a,bender_wrap_integer(42));bender_collect();
        assert(a->count==2 && bender_unwrap_integer(a->data[1])==42 && !callbacks);
        bender_gcunroot(bender_wrap_array(a));
    }
}
static void saturated(void) {
    BenderArray *a=fresh();Bender *data=a->data;
    size_t panic_bytes=error_charge("array overflow");
    size_t pressure=bender_vm.next_collection;uint32_t flags=a->gc.flags;
    allocator_calls=0;watched=data;hook_mode=1;
    BenderTryState state;BenderSignal signal=bender_try(&state);
    if(!signal && !setjmp(allocator_escape)) bender_array_ensure(a,INT32_MAX,2);
    watched=NULL;hook_mode=0;bender_restore(&state);
    if((uint64_t)INT32_MAX>SIZE_MAX/sizeof(Bender)) {
        assert(signal==BENDER_SIGNAL_ERROR && !allocator_calls);
        assert(!strcmp((const char *)bender_unwrap_string(state.payload),"array overflow"));
        pressure+=panic_bytes;
        puts("ABI byte overflow rejected before allocation");
    } else {
        assert(!signal && allocator_calls==1 && observed==(size_t)INT32_MAX*sizeof(Bender));
        puts("ABI byte overflow unreachable for positive int32 target; saturated request intercepted without allocation");
    }
    unchanged(a,data,1,pressure,flags);bender_gcunroot(bender_wrap_array(a));
}
static void failed_allocation(void) {
    BenderArray *a=fresh();Bender *data=a->data;size_t pressure=bender_vm.next_collection;uint32_t flags=a->gc.flags;
    allocator_calls=oom_seen=0;watched=data;hook_mode=2;
    if(!setjmp(oom_escape)) bender_array_ensure(a,2,2);
    watched=NULL;hook_mode=0;
    assert(allocator_calls==1 && oom_seen==1 && observed==4*sizeof(Bender));
    unchanged(a,data,1,pressure,flags);bender_gcunroot(bender_wrap_array(a));
}
static void negative_constructor(void) {
    BenderArray *a=bender_array(INT32_MIN);bender_gcroot(bender_wrap_array(a));
    size_t pressure=bender_vm.next_collection;
    bender_array_ensure(a,1,1);
    assert(a->capacity==1 && a->count==0 && a->data);
    /* Existing size_t pressure accounting, widened subtraction then modulo
     * size_t multiplication/addition. No signed overflow or global rewrite. */
    assert(bender_vm.next_collection==pressure+(size_t)((int64_t)1-INT32_MIN)*sizeof(Bender));
    bender_array_push(a,sentinel);bender_collect();assert(bender_equals(a->data[0],sentinel));
    bender_gcunroot(bender_wrap_array(a));
}
int main(void) {
    /* This harness intercepts realloc itself, not the backing-store API.
     * Keep that allocator-failure contract on its original malloc arm;
     * array-cells-parity.ben covers ensure with cells enabled. */
#if defined(BENDER_ARRAY_CELLS) && BENDER_ARRAY_CELLS
    unsetenv("BENDER_ARRAY_CELLS");
#endif
    assert(!bender_init());bender_vm.quantum=0;
    sentinel=bender_wrap_abstract(bender_abstract(&sentinel_type,1));bender_gcroot(sentinel);
    printf("ABI Bender=%zu size_t=%zu byte_limit=%zu\n",sizeof(Bender),sizeof(size_t),SIZE_MAX/sizeof(Bender));
    for(int p=0;p<=1;p++)for(int g=0;g<3;g++)rejected((int32_t[]){0,-1,INT32_MIN}[g],p);
    noops();positive();saturated();failed_allocation();negative_constructor();
    assert(!watched && !callbacks);bender_deinit();
    puts("AI-authored ensure validation/no-op/positive/saturation/OOM-atomicity/callback/GC tests passed");return 0;
}

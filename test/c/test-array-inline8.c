/* AI-authored exact-source experimental inline8 lifecycle contract tests. */
#include "../../src/core/bender-features.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <setjmp.h>
#include <pthread.h>

#ifdef NDEBUG
#error "The inline8 lifecycle fixture requires active assertions"
#endif
static void *interior;
static int fail_malloc,oom_seen;
static size_t requested;
static jmp_buf oom;
static void *hook_malloc(size_t n){if(fail_malloc){requested=n;return NULL;}return malloc(n);}
static void *hook_realloc(void *p,size_t n){assert(!interior || p!=interior);return realloc(p,n);}
static void hook_free(void *p){assert(!interior || p!=interior);free(p);}
#define bender_malloc(N) hook_malloc(N)
#define bender_realloc(P,N) hook_realloc((P),(N))
#define bender_free(P) hook_free(P)
#define BENDER_OUT_OF_MEMORY do{oom_seen++;longjmp(oom,1);}while(0)
#include INLINE8_AMALGAMATION
#define TEST_OWNERSHIP_BIT 0x10000u
static int flagged(BenderArray *a){return !!(a->gc.flags&TEST_OWNERSHIP_BIT);}
static BenderTable *env;
static Bender eval(const char *src){Bender out;assert(!bender_dostring(env,src,"inline8-test.ben",&out));bender_gcroot(out);return out;}
static BenderArray *make8(void){return bender_unwrap_array(eval("@[0 1 2 3 4 5 6 7]"));}
static void values(BenderArray *a,int n){assert(a->count==n);for(int i=0;i<n;i++)assert(bender_unwrap_integer(a->data[i])==i);}
static void lifecycle(void){
 BenderArray *a=make8();values(a,8);
#ifdef TEST_EXPECT_INLINE8
 assert(flagged(a)); /* failing-first baseline: original VM births are classic */
#endif
#ifdef BENDER_EXPERIMENTAL_ARRAY_INLINE8
 assert(flagged(a));interior=a->data;Bender *old=a->data;uint32_t flags=a->gc.flags;
 /* Disable births while this object remains inline-owned. */
 bender_vm.array_inline8=0;BenderArray *off=make8();assert(!flagged(off));
 size_t pressure=bender_vm.next_collection;fail_malloc=1;oom_seen=0;
 if(!setjmp(oom))bender_array_ensure(a,9,2);
 fail_malloc=0;assert(oom_seen==1 && requested==18*sizeof(Bender));
 assert(a->data==old && a->capacity==8 && a->gc.flags==flags && bender_vm.next_collection==pressure && bender_vm.array_inline8==0);values(a,8);
 bender_array_ensure(a,9,2);assert(!flagged(a) && a->data!=old && a->capacity==18);values(a,8);
 assert(bender_vm.next_collection==pressure+18*sizeof(Bender) && bender_vm.array_inline8==0);
 interior=NULL;
 bender_vm.array_inline8=1;a=make8();bender_vm.array_inline8=0;interior=a->data;bender_array_setcount(a,3);Bender argv[]={bender_wrap_array(a)};
 cfun_array_trim(1,argv);assert(flagged(a) && a->capacity==3 && bender_vm.array_inline8==0);values(a,3);
 bender_array_push(a,bender_wrap_integer(3));assert(!flagged(a) && bender_vm.array_inline8==0);values(a,4);interior=NULL;
 bender_vm.array_inline8=1;a=make8();bender_vm.array_inline8=0;interior=a->data;argv[0]=bender_wrap_array(a);cfun_array_clear(1,argv);assert(a->count==0 && a->capacity==8 && flagged(a));
 cfun_array_trim(1,argv);assert(!a->data && a->capacity==0 && !flagged(a) && bender_vm.array_inline8==0);interior=NULL;bender_array_push(a,bender_wrap_integer(0));values(a,1);
 bender_vm.array_inline8=1;a=make8();interior=a->data;bender_vm.array_inline8=0;
 bender_gcunroot(bender_wrap_array(a));bender_collect();assert(bender_vm.array_inline8==0);interior=NULL;
 bender_vm.array_inline8=1;a=make8();interior=a->data;Bender self[]={bender_wrap_array(a),bender_wrap_array(a)};cfun_array_concat(2,self);assert(a->count==16 && !flagged(a));for(int i=0;i<16;i++)assert(bender_unwrap_integer(a->data[i])==i%8);interior=NULL;
 a=make8();interior=a->data;self[0]=self[1]=bender_wrap_array(a);cfun_array_join(2,self);assert(a->count==16 && !flagged(a));for(int i=0;i<16;i++)assert(bender_unwrap_integer(a->data[i])==i%8);interior=NULL;
#else
 assert(!flagged(a));
 /* Legacy per-type bit stays user-owned when compiled out. */
 a->gc.flags|=TEST_OWNERSHIP_BIT;bender_array_ensure(a,9,2);assert(flagged(a));Bender argv[]={bender_wrap_array(a)};cfun_array_clear(1,argv);cfun_array_trim(1,argv);assert(flagged(a) && !a->data);a->gc.flags&=~TEST_OWNERSHIP_BIT;
#endif
}
static void exclusion_and_gc(void){
 Bender v[8];for(int i=0;i<8;i++)v[i]=bender_wrap_integer(i);
 BenderArray *a=bender_array_n(v,8);bender_gcroot(bender_wrap_array(a));assert(!flagged(a));
 a=bender_array(8);bender_gcroot(bender_wrap_array(a));assert(!flagged(a));
 a=bender_array_weak(8);bender_gcroot(bender_wrap_array(a));assert(!flagged(a));
 a=bender_unwrap_array(eval("@[0 1 2 3 4 5 6]"));assert(!flagged(a));
 a=bender_unwrap_array(eval("@[0 1 2 3 4 5 6 7 8]"));assert(!flagged(a));
 /* Classic scratch constructor exercised via actual ASM, not public array_n. */
 a=bender_unwrap_array(eval("((asm '{:arity 0 :slotcount 2 :bytecode [(ldn 1) (ldi 0 1) (push3 0 0 0) (push3 0 0 0) (push2 0 0) (mkscr 0 1) (ret 0)]}))"));assert(!flagged(a) && a->count==8);
 Bender cycle=eval("(let [x @[0 1 2 3 4 5 6 7]] (put x 0 x) x)");a=bender_unwrap_array(cycle);bender_collect();assert(bender_equals(a->data[0],cycle));
 BenderBuffer *buffer=bender_buffer(0);bender_gcroot(bender_wrap_buffer(buffer));bender_marshal(buffer,cycle,NULL,0);
 Bender decoded=bender_unmarshal(buffer->data,buffer->count,0,NULL,NULL);bender_gcroot(decoded);BenderArray *copy=bender_unwrap_array(decoded);assert(!flagged(copy) && bender_equals(copy->data[0],decoded));bender_collect();assert(bender_equals(copy->data[0],decoded));
 /* Dropped inline objects must deinit without freeing interior payload. */
 for(int i=0;i<100;i++){BenderArray *x=make8();interior=flagged(x)?x->data:NULL;
#ifdef BENDER_EXPERIMENTAL_ARRAY_INLINE8
 assert(flagged(x));
#endif
 bender_gcunroot(bender_wrap_array(x));bender_collect();interior=NULL;}
}
static int expected_birth(void) {
#ifdef BENDER_EXPERIMENTAL_ARRAY_INLINE8
 return bender_vm.array_inline8;
#else
 return 0;
#endif
}
static void *worker(void *unused) {
 (void)unused;assert(!bender_init());
#ifdef BENDER_EXPERIMENTAL_ARRAY_INLINE8
 const char *setting=getenv("BENDER_ARRAY_INLINE8");assert(bender_vm.array_inline8==(setting && !strcmp(setting,"1")));
#endif
 BenderTable *e=bender_core_env(NULL);bender_gcroot(bender_wrap_table(e));Bender out;
 assert(!bender_dostring(e,"@[0 1 2 3 4 5 6 7]","inline8-worker.ben",&out));assert(flagged(bender_unwrap_array(out))==expected_birth());bender_deinit();return NULL;
}
static void parked_observation(void) {
 Bender out=eval("(fn [] (var x @[0 1 2 3 4 5 6 7]) (yield x) (put x 0 x) x)");
 BenderFiber *f=bender_fiber(bender_unwrap_function(out),64,0,NULL);bender_gcroot(bender_wrap_fiber(f));Bender value;
 assert(bender_continue(f,bender_wrap_nil(),&value)==BENDER_SIGNAL_YIELD);
 BenderArray *a=bender_unwrap_array(value);assert(flagged(a)==expected_birth());values(a,8);
 int found=0;for(int i=0;i<bender_fiber_frame(f)->func->def->slotcount;i++)if(bender_equals(f->data[f->frame+i],value))found++;
 assert(found>0);bender_collect();values(a,8);
 assert(bender_continue(f,bender_wrap_nil(),&value)==BENDER_SIGNAL_OK);assert(bender_equals(bender_unwrap_array(value)->data[0],value));
 bender_gcunroot(bender_wrap_fiber(f));
}
int main(void){assert(!bender_init());bender_vm.quantum=0;env=bender_core_env(NULL);bender_gcroot(bender_wrap_table(env));
#ifdef BENDER_EXPERIMENTAL_ARRAY_INLINE8
 const char *setting=getenv("BENDER_ARRAY_INLINE8");assert(bender_vm.array_inline8==(setting && !strcmp(setting,"1")));
#else
#ifdef BENDER_ARRAY_FLAG_INLINE8
#error compile-off must not reserve legacy array flag
#endif
#endif
 printf("ABI Array=%zu Bender=%zu compiled=%d\n",sizeof(BenderArray),sizeof(Bender),
#ifdef BENDER_EXPERIMENTAL_ARRAY_INLINE8
 1
#else
 0
#endif
 );
 pthread_t thread;assert(!pthread_create(&thread,NULL,worker,NULL));assert(!pthread_join(thread,NULL));
#ifdef BENDER_EXPERIMENTAL_ARRAY_INLINE8
 if(bender_vm.array_inline8){lifecycle();exclusion_and_gc();}else{assert(!flagged(make8()));}
 printf("layout Inline8=%zu tail_offset=%zu tail_alignment=%zu classic_class=%d inline_class=%d\n",sizeof(BenderArrayInline8),offsetof(BenderArrayInline8,values),offsetof(BenderInline8Alignment,value),bender_slab_class_for(sizeof(BenderArray)),bender_slab_class_for(sizeof(BenderArrayInline8)));
#else
 lifecycle();exclusion_and_gc();
#endif
 parked_observation();assert(!interior);bender_deinit();
 assert(!bender_init());
#ifdef BENDER_EXPERIMENTAL_ARRAY_INLINE8
 setting=getenv("BENDER_ARRAY_INLINE8");assert(bender_vm.array_inline8==(setting && !strcmp(setting,"1")));
#endif
#ifdef BENDER_EXPERIMENTAL_ARRAY_INLINE8
 /* Init again and leave a live inline object for deinit while births stay0. */
 bender_vm.array_inline8=1;env=bender_core_env(NULL);bender_gcroot(bender_wrap_table(env));BenderArray *dying=make8();interior=dying->data;bender_vm.array_inline8=0;
#endif
 bender_deinit();interior=NULL;puts("AI-authored inline8 init/reinit/worker/parked/lifecycle/exclusions/cycles/GC contracts passed");return 0;}

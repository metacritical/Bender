/* AI-authored bounded original-source public/direct ensure observation.
 * Hook logs and longjmps BEFORE libc allocation or array/GC publication. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <setjmp.h>
#include <assert.h>
static void *watched;
static size_t observed_bytes;
static int intercepted,invalid_requests;
static jmp_buf escape;
static void *guarded_realloc(void *ptr,size_t bytes) {
 if(watched && ptr==watched){observed_bytes=bytes;intercepted++;longjmp(escape,1);}
 return realloc(ptr,bytes);
}
#define bender_realloc(P,N) guarded_realloc((P),(N))
#include ARRAY_AMALGAMATION
static void attempt(int32_t requested,int32_t growth,int public_binding){
 BenderArray *array=bender_array_n((Bender[]){bender_wrap_integer(71)},1);
 Bender root=bender_wrap_array(array);bender_gcroot(root);
 Bender *old=array->data;uint32_t flags=array->gc.flags;size_t collection=bender_vm.next_collection;
 intercepted=0;observed_bytes=SIZE_MAX;watched=old;
 if(!setjmp(escape)){
  if(public_binding){Bender argv[3]={root,bender_wrap_integer(requested),bender_wrap_integer(growth)};assert(bender_equals(cfun_array_ensure(3,argv),root));}
  else bender_array_ensure(array,requested,growth);
 }
 watched=NULL; /* disarm prior to any VM/GC/cleanup work */
 assert(array->data==old && array->count==1 && array->capacity==1 && array->gc.flags==flags);
 assert(bender_vm.next_collection==collection && bender_unwrap_integer(old[0])==71);
 int invalid=requested>1 && growth<1;
 if(invalid && intercepted)invalid_requests++;
 printf("api=%s request=%d growth=%d allocator_calls=%d attempted_bytes=%zu invalid_actual_resize=%d before_allocator_escape=%d unchanged_fields_content_pressure=1\n",public_binding?"array/ensure-binding":"bender_array_ensure",requested,growth,intercepted,observed_bytes,invalid,intercepted);
 assert(intercepted==(requested>1));
 bender_collect();assert(array->data==old && bender_unwrap_integer(old[0])==71);bender_gcunroot(root);
}
int main(int argc,char **argv){
 (void)argv;assert(!bender_init());bender_vm.quantum=0;
 printf("sizeof(Bender)=%zu sizeof(size_t)=%zu SIZE_MAX=%zu\n",sizeof(Bender),sizeof(size_t),SIZE_MAX);
 attempt(1,0,0);attempt(1,-1,0);attempt(0,0,0);attempt(-1,INT32_MIN,0);attempt(1,INT32_MIN,1);
 for(int mode=0;mode<=1;mode++){attempt(2,0,mode);attempt(2,-1,mode);attempt(2,INT32_MIN,mode);attempt(2,1,mode);attempt(2,2,mode);}
 attempt(INT32_MAX,2,0);
 assert(!watched);bender_deinit();
 printf("invalid_actual_resizes_reaching_allocator=%d no_hazardous_allocator_or_access_executed=1\n",invalid_requests);
 if(argc>1 && invalid_requests){fputs("FAIL contract: invalid actual resize reached allocator\n",stderr);return 1;}
 return 0;
}

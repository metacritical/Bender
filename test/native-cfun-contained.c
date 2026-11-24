/* AI-authored containment gate: old generated-helper call shape still links,
 * but must refuse untouched before any direct C invocation or poll. */
#include "state.h"
#include "fiber.h"
#include <bender-native-cfun.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static int attempts,vm_calls;
static BenderCFunction append;
/* A regular interpreter C call wrapper counts effects. This is not on the
 * native allowlist: direct helper containment must hold for all identities. */
static Bender counted_append(int32_t argc,Bender *argv){vm_calls++;return append(argc,argv);}
static BenderNativeStep stale_execute(BenderFiber *f,BenderFuncDef *d,uint32_t **pc){
 if(*pc!=d->bytecode+1)return BENDER_NATIVE_VM;
 Bender slots[3];memcpy(slots,f->data+f->frame,sizeof slots);Bender args[2];memcpy(args,f->data+f->stackstart,sizeof args);
 int frame=f->frame,top=f->stacktop,start=f->stackstart,remaining=bender_vm.quantum_remaining;uint32_t flags=f->flags;uint32_t *saved=bender_fiber_frame(f)->pc;
 uint32_t *next=(uint32_t *)(uintptr_t)1;attempts++;
 /* Deliberately bypass init-time flag containment to prove helper fail-closed
  * even for an embedder/stale generated descriptor forcing the dirty flag. */
 bender_vm.native_main_cfun=1;
 assert(bender_native_cfun_call(f,d,*pc,&next,BENDER_NATIVE_CFUN_APPEND_BYTES_V1)==BENDER_NATIVE_CFUN_REFUSE);
 assert(next==(uint32_t *)(uintptr_t)1&&f->frame==frame&&f->stacktop==top&&f->stackstart==start&&f->flags==flags&&bender_fiber_frame(f)->pc==saved&&remaining==bender_vm.quantum_remaining);
 assert(!memcmp(slots,f->data+f->frame,sizeof slots)&&!memcmp(args,f->data+f->stackstart,sizeof args));
 assert(!bender_native_reason_stat(BENDER_NATIVE_REASON_CFUN_SUCCESS));
 return BENDER_NATIVE_VM;
}
int main(void){
 assert(!bender_init());assert(!bender_vm.native_main_cfun);BenderTable *env=bender_core_env(NULL);bender_gcroot(bender_wrap_table(env));Bender value;
 assert(bender_resolve(env,bender_csymbol("buffer/push-byte"),&value));append=bender_unwrap_cfunction(value);
 assert(!bender_dostring(env,"(asm {:arity 3 :slotcount 3 :bytecode '[(push2 0 1) (call 0 2) (ret 0)]})","contained-cfun",&value));BenderFunction *fn=bender_unwrap_function(value);bender_gcroot(value);
 uint64_t mask=2;BenderNativeCode code={0};code.execute=stale_execute;code.words=fn->def->bytecode;code.region_mask=&mask;code.length=3;code.slotcount=3;code.arity=code.min_arity=code.max_arity=3;code.flags=fn->def->flags;code.region_mask_words=1;code.shift_boundary_contract=1;assert(bender_native_register(fn,&code));
 /* Both actual approved old identity and a counted ordinary C wrapper must
  * follow the interpreter path, append exactly one byte, return same buffer. */
 for(int actual=0;actual<2;actual++){
  BenderBuffer *buffer=bender_buffer(0);Bender args[]={bender_wrap_buffer(buffer),bender_wrap_number(255),bender_wrap_cfunction(actual?append:counted_append)};
  BenderFiber *f=bender_fiber(fn,128,3,args);bender_gcroot(bender_wrap_fiber(f));bender_vm.quantum=0;Bender result;
  assert(bender_continue(f,bender_wrap_nil(),&result)==BENDER_SIGNAL_OK);assert(buffer->count==1&&buffer->data[0]==255&&bender_unwrap_buffer(result)==buffer);
  assert(!bender_native_reason_stat(BENDER_NATIVE_REASON_CFUN_SUCCESS));bender_gcunroot(bender_wrap_fiber(f));
 }
 assert(attempts==2&&vm_calls==1);printf("contained old-helper attempts=%d direct-success=0 interpreter-counted-calls=%d exact-appends=2 output=ff,ff\n",attempts,vm_calls);bender_deinit();return 0;
}

/* AI-authored gate-only macrooff VM semantic counterpart; never native proof. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include NATIVE_LENGTH_C
static int calls;
static size_t hook(void *p,size_t n){(void)p;(void)n;calls++;return 17;}
static const BenderAbstractType hooked={.name="n1-macrooff-hook",.length=hook};
static BenderFunction *fn(const BenderNativeCode *code){
 BenderFuncDef *d=bender_funcdef_alloc();d->slotcount=code->slotcount;d->arity=code->arity;d->min_arity=code->min_arity;d->max_arity=code->max_arity;d->flags=code->flags;d->bytecode_length=code->length;d->bytecode=bender_malloc((size_t)code->length*sizeof(uint32_t));memcpy(d->bytecode,code->words,(size_t)code->length*sizeof(uint32_t));assert(!bender_verify(d));BenderFunction *f=bender_thunk(d);bender_gcroot(bender_wrap_function(f));return f;
}
int main(void){
 assert(!bender_init());bender_vm.quantum=0;
 BenderFunction *f=fn(&nx_206_code);assert(!bender_native_register(f,&nx_206_code));assert(!f->def->native_code);
 Bender out,arg=bender_cstringv("abcd");assert(bender_pcall(f,1,&arg,&out,NULL)==BENDER_SIGNAL_OK);assert(bender_unwrap_integer(out)==4);
 arg=bender_wrap_abstract(bender_abstract(&hooked,1));bender_gcroot(arg);calls=0;assert(bender_pcall(f,1,&arg,&out,NULL)==BENDER_SIGNAL_OK);assert(calls==1 && bender_unwrap_integer(out)==17);
 arg=bender_wrap_nil();assert(bender_pcall(f,1,&arg,&out,NULL)==BENDER_SIGNAL_ERROR);
 for(int budget=1;budget<=2;budget++){
  BenderFunction *loop=fn(&nx_205_code);assert(!bender_native_register(loop,&nx_205_code));
  arg=bender_wrap_array(bender_array_n((Bender[]){bender_wrap_nil(),bender_wrap_true(),bender_wrap_false(),bender_wrap_integer(4)},4));
  BenderFiber *fiber=bender_fiber(loop,64,1,&arg);bender_gcroot(bender_wrap_fiber(fiber));
  bender_vm.quantum=1;bender_vm.quantum_inherit=budget;
  assert(bender_continue(fiber,bender_wrap_nil(),&out)==BENDER_SIGNAL_INTERRUPT);
  assert(bender_fiber_frame(fiber)->pc==loop->def->bytecode+5 && fiber->stacktop-fiber->stackstart==budget*2);
  assert(bender_unwrap_integer(fiber->data[fiber->frame+1])==budget*4);
  for(int i=fiber->stackstart;i<fiber->stacktop;i++)assert(bender_equals(fiber->data[i],arg));
  bender_collect();bender_vm.quantum=0;
  assert(bender_continue(fiber,bender_wrap_nil(),&out)==BENDER_SIGNAL_OK);
  assert(bender_tuple_length(bender_unwrap_tuple(out))==10);
  for(int i=0;i<10;i++)assert(bender_equals(bender_unwrap_tuple(out)[i],arg));
  bender_gcunroot(bender_wrap_fiber(fiber));bender_gcunroot(bender_wrap_function(loop));
 }
 assert(nx_206_entries==0 && nx_205_entries==0);
 for(int i=0;i<nx_206_code.length;i++)assert(nx_206_retired[i]==0 && !nx_206_retired_overflow[i]);
 for(int i=0;i<nx_205_code.length;i++)assert(nx_205_retired[i]==0 && !nx_205_retired_overflow[i]);
 for(int i=0;i<=BENDER_NATIVE_STAT_GC_PROCESS_MINOR;i++)assert(bender_native_stat(i)==0);
 bender_deinit();puts("N1 macrooff registration refused; VM LENGTH/callback/error/PUSH2 quantum semantics passed; entries/retirement/stats zero");return 0;
}

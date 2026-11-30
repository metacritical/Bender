/* AI-authored exact original-PC, slot-bit and unretired-poll replay. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "tvec.h"
static unsigned region_entries, region_exits;
#define NX_TV_REGION_ENTER() (++region_entries)
#define NX_TV_REGION_EXIT() (++region_exits)
#include NATIVE_EXECUTOR_C
static BenderFunction *lookup(BenderTable *e, const char *s) {
 Bender x; assert(bender_resolve(e,bender_csymbol(s),&x)); return bender_unwrap_function(x);
}
static void replay(BenderTable *e,BenderFunction *fn,const BenderNativeCode *code,const char *make) {
 /* One credit expires before retiring the poll in the VM itself. */
 for (int k=0; k<3; k++) {
  const int budgets[]={2,3,7}; int budget=budgets[k];

  Bender na,nb,x,y;
  bender_vm.quantum=0;
  assert(!bender_dostring(e,make,"vector-input",&na)); bender_gcroot(na);
  assert(!bender_dostring(e,make,"vector-input",&nb)); bender_gcroot(nb);
  BenderFiber *a=bender_fiber(fn,64,1,&na), *b=bender_fiber(fn,64,1,&nb);
  bender_gcroot(bender_wrap_fiber(a)); bender_gcroot(bender_wrap_fiber(b));
  BenderSignal sa, sb;
  Bender va[256]={na},vb[256]={nb}; int vectors=1;
  do {
  fn->def->native_code=NULL; bender_vm.quantum=1;
  bender_vm.quantum_inherit=budget;
  sa=bender_continue(a,bender_wrap_nil(),&x);
  int counter=bender_vm.quantum_remaining;
  assert(bender_native_register(fn,code));
  bender_vm.quantum=1; bender_vm.quantum_inherit=budget;
  sb=bender_continue(b,bender_wrap_nil(),&y);
  assert(sa==sb && counter==bender_vm.quantum_remaining);
  if(sa==BENDER_SIGNAL_OK) {
    assert(bender_equals(x,y));
    /* Return pops the frame; rooted handles retain final vector storage. */
    assert(a->frame==0 && b->frame==0);
    assert(vectors>0);
    for(int j=0;j<vectors;j++) {
     BenderTVec *u=bender_unwrap_abstract(va[j]), *v=bender_unwrap_abstract(vb[j]);
     assert(u->kind==v->kind && u->length==v->length);
     assert(u->block->bytes==v->block->bytes);
     assert(!memcmp(u->data,v->data,u->block->bytes));
    }
    break;
   }
  assert(sa==BENDER_SIGNAL_INTERRUPT);
  BenderStackFrame *fa=bender_fiber_frame(a), *fb=bender_fiber_frame(b);
  assert(fa->pc-fa->func->def->bytecode==fb->pc-fb->func->def->bytecode);
  assert(a->frame==b->frame && a->stacktop==b->stacktop);
  for(int i=0;i<fn->def->slotcount;i++) {
   Bender u=a->data[a->frame+i],v=b->data[b->frame+i];
   assert(bender_type(u)==bender_type(v));
   if(bender_checktype(u,BENDER_NUMBER)) {
    double du=bender_unwrap_number(u),dv=bender_unwrap_number(v); assert(!memcmp(&du,&dv,8));
   } else if(bender_checktype(u,BENDER_ABSTRACT)) {
    if(bender_tvec_check(u)) {
     assert(bender_tvec_check(v));
     int seen=0;
     for(int j=0;j<vectors;j++) if(bender_equals(va[j],u)) seen=1;
     if(!seen) {
      assert(vectors<256); va[vectors]=u; vb[vectors++]=v;
      bender_gcroot(u); bender_gcroot(v);
     }
     BenderTVec *tu=bender_unwrap_abstract(u), *tv=bender_unwrap_abstract(v);
     assert(tu->kind==tv->kind && tu->length==tv->length);
     assert(tu->block->bytes==tv->block->bytes);
     assert(!memcmp(tu->data,tv->data,tu->block->bytes));
    } else assert(bender_equals(u,v));
   } else assert(bender_equals(u,v));
  }
  } while(sa==BENDER_SIGNAL_INTERRUPT);
  for(int j=0;j<vectors;j++) { bender_gcunroot(va[j]); bender_gcunroot(vb[j]); }
   bender_gcunroot(bender_wrap_fiber(a)); bender_gcunroot(bender_wrap_fiber(b));
 }
}
int main(void) {
 bender_init(); bender_vm.quantum=0; BenderTable *e=bender_core_env(NULL);
 assert(!bender_dostring(e,"(defn direct [a] (def n (length a)) (var i 0) (var sum 0) (while (< i n) (+= sum (in a i)) (put a i sum) (++ i)) sum) (defn callable [a] (def n (length a)) (var i 0) (var sum 0) (while (< i n) (+= sum (a i)) (++ i)) sum)","test/fixtures/native-tvec-region-quantum.ben",NULL));
 replay(e,lookup(e,"direct"),&nx_1_code,"(tvec/new :s32 4 1)"); replay(e,lookup(e,"callable"),&nx_2_code,"(tvec/new :f64 4 1)");
 #ifndef EXPECT_BOXED
 assert(region_entries>0 && region_entries==region_exits);
 #endif
 printf("region telemetry entries=%u exits=%u\n",region_entries,region_exits);
 puts("region quantum 2/3/7 full-run original-PC replay passed"); bender_deinit(); return 0;
}

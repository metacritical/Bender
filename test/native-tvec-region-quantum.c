/* AI-authored exact original-PC, slot-bit and unretired-poll replay. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "tvec.h"
static unsigned region_entries, region_exits, region_strips;
static int inject_external, collect_boundaries, inject_before_room;
static unsigned boundary_collections;
static void strip_enter(void) {
 ++region_strips;
 if (inject_external) { inject_external=0; bender_vm.auto_suspend=1; }
}
static void strip_boundary(void) {
 if (inject_before_room) { inject_before_room=0; bender_vm.auto_suspend=1; }
 if (collect_boundaries && boundary_collections<32) { bender_collect(); ++boundary_collections; }
}
#define NX_TV_REGION_STRIP() strip_enter()
#define NX_TV_REGION_BOUNDARY() strip_boundary()
#define NX_TV_REGION_ENTER() (++region_entries)
#define NX_TV_REGION_EXIT() (++region_exits)
#ifdef REJECT_STRIP_CAPABILITY
#include <bender-native-poll.h>
static int reject_strip_view(uint32_t version, uint32_t size, BenderNativePollView *out) {
 (void)version; (void)size; (void)out; return 0;
}
#define bender_native_poll_view reject_strip_view
#endif
#include NATIVE_EXECUTOR_C
static BenderFunction *lookup(BenderTable *e, const char *s) {
 Bender x; assert(bender_resolve(e,bender_csymbol(s),&x)); return bender_unwrap_function(x);
}
static void replay(BenderTable *e,BenderFunction *fn,const BenderNativeCode *code,const char *make) {
 /* One credit expires before retiring the poll in the VM itself. */
 const int budgets[]={0,2,3,7,4095,4096,4097,8191,8192,8193,20000};
 for (unsigned k=0; k<sizeof(budgets)/sizeof(*budgets); k++) {
  int budget=budgets[k];

  Bender na,nb,x,y;
  bender_vm.quantum=0;
  assert(!bender_dostring(e,make,"vector-input",&na)); bender_gcroot(na);
  assert(!bender_dostring(e,make,"vector-input",&nb)); bender_gcroot(nb);
  BenderFiber *a=bender_fiber(fn,64,1,&na), *b=bender_fiber(fn,64,1,&nb);
  bender_gcroot(bender_wrap_fiber(a)); bender_gcroot(bender_wrap_fiber(b));
  BenderSignal sa, sb;
  Bender va[256]={na},vb[256]={nb}; int vectors=1;
  do {
  fn->def->native_code=NULL; bender_vm.quantum=budget != 0;
  bender_vm.quantum_inherit=budget;
  sa=bender_continue(a,bender_wrap_nil(),&x);
  int counter=bender_vm.quantum_remaining;
  assert(bender_native_register(fn,code));
  bender_vm.quantum=budget != 0; bender_vm.quantum_inherit=budget;
  sb=bender_continue(b,bender_wrap_nil(),&y);
  assert(sa==sb && counter==bender_vm.quantum_remaining);
  if(sa==BENDER_SIGNAL_ERROR) {
    assert(bender_equals(x,y));
    BenderTVec *u=bender_unwrap_abstract(na), *v=bender_unwrap_abstract(nb);
    assert(!memcmp(u->data,v->data,u->block->bytes));
    break;
   }
  if(sa==BENDER_SIGNAL_OK) {
    if (!bender_equals(x,y)) fprintf(stderr,"result mismatch budget=%d input=%s vm=%g native=%g\n",budget,make,bender_unwrap_number(x),bender_unwrap_number(y));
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
static void external_arrival(BenderTable *e) {
 Bender v, result;
 bender_vm.quantum=0;
 assert(!bender_dostring(e,"(tvec/new :s32 8200 1)","external-input",&v));
 bender_gcroot(v);
 BenderFunction *fn=lookup(e,"direct"); assert(bender_native_register(fn,&nx_1_code));
 BenderFiber *f=bender_fiber(fn,64,1,&v); bender_gcroot(bender_wrap_fiber(f));
 inject_external=1; unsigned start=region_strips;
 assert(bender_continue(f,bender_wrap_nil(),&result)==BENDER_SIGNAL_INTERRUPT);
 assert(region_strips==start+1 && !inject_external);
 BenderStackFrame *frame=bender_fiber_frame(f);
 assert(frame->pc-fn->def->bytecode==9); /* original, unretired latch */
 assert(bender_unwrap_number(f->data[f->frame+2])==4097);
 assert(bender_unwrap_number(f->data[f->frame+3])==4097);
 BenderTVec *tv=bender_unwrap_abstract(v);
 for(int i=0;i<8200;i++) assert(((int32_t *)tv->data)[i]==(i<4097 ? i+1 : 1));
 bender_vm.auto_suspend=0;
 assert(bender_continue(f,bender_wrap_nil(),&result)==BENDER_SIGNAL_OK);
 assert(bender_unwrap_number(result)==8200);
 bender_gcunroot(bender_wrap_fiber(f));
 /* Suspend already pending at reservation must prevent all strip effects. */
 f=bender_fiber(fn,64,1,&v); bender_gcroot(bender_wrap_fiber(f));
 inject_before_room=1; start=region_strips;
 assert(bender_continue(f,bender_wrap_nil(),&result)==BENDER_SIGNAL_INTERRUPT);
 assert(region_strips==start && !inject_before_room);
 assert(bender_fiber_frame(f)->pc-fn->def->bytecode==9);
 assert(bender_unwrap_number(f->data[f->frame+2])==1);
 bender_vm.auto_suspend=0;
 bender_gcunroot(bender_wrap_fiber(f)); bender_gcunroot(v);
}
int main(void) {
 bender_init(); bender_vm.quantum=0; BenderTable *e=bender_core_env(NULL); bender_gcroot(bender_wrap_table(e));
 assert(!bender_dostring(e,"(defn direct [a] (def n (length a)) (var i 0) (var sum 0) (while (< i n) (+= sum (in a i)) (put a i sum) (++ i)) sum) (defn callable [a] (def n (length a)) (var i 0) (var sum 0) (while (< i n) (+= sum (a i)) (++ i)) sum) (defn bounds [a] (def n (+ 1 (length a))) (var i 0) (var sum 0) (while (< i n) (+= sum (a i)) (++ i)) sum) (defn branch [a] (def n (length a)) (var i 0) (var tmp 99) (while (< i n) (if (< i 1) (set tmp (in a i))) (++ i)) tmp)","test/fixtures/native-tvec-region-quantum.ben",NULL));
 #ifdef COLLECT_STRIP_BOUNDARIES
 collect_boundaries=1;
 #endif
 const int trips[]={0,1,4,4095,4096,4097,8200};
 /* 4096*p is reserved C; disabled, C-1/C/C+1 and multiple strips
  * accompany tiny expiry traces. Each interrupt compares original PC,
  * counter, scalar bits and vector bytes, including the unretired latch. */
 for(unsigned t=0;t<sizeof(trips)/sizeof(*trips);t++) {
  char make[80];
  snprintf(make,sizeof make,"(tvec/new :s32 %d 1)",trips[t]);
  replay(e,lookup(e,"direct"),&nx_1_code,make);
  snprintf(make,sizeof make,"(tvec/new :f64 %d 1)",trips[t]);
  replay(e,lookup(e,"callable"),&nx_2_code,make);
 }
 replay(e,lookup(e,"branch"),&nx_4_code,"(tvec/new :f64 8200 1)");
 replay(e,lookup(e,"bounds"),&nx_3_code,"(tvec/new :f64 4 1)");
 replay(e,lookup(e,"direct"),&nx_1_code,"(tvec/from :s32 [1073741824 1073741824 1])");
 #if !defined(EXPECT_BOXED) && !defined(REJECT_STRIP_CAPABILITY) && !defined(BENDER_NO_INTERPRETER_INTERRUPT)
 assert(region_entries>0 && region_entries==region_exits);
 #endif
 #ifdef REJECT_STRIP_CAPABILITY
 assert(!region_strips && !region_entries);
 #endif
 #ifdef EXPECT_STRIPS
 external_arrival(e);
 assert(region_strips>0);
 #ifdef COLLECT_STRIP_BOUNDARIES
 assert(boundary_collections>0);
 #endif
 #endif
 printf("region telemetry entries=%u exits=%u strips=%u\n",region_entries,region_exits,region_strips);
 puts("region quantum tiny/strip-edge/large budgets and prefix failures: full original-PC replay passed"); bender_deinit(); return 0;
}

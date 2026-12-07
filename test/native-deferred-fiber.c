/* AI-authored real poll/park/status/major-GC comparison, no mock poll observer. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include FIBER_EAGER_C
#include FIBER_DEFERRED_C
static BenderFunction *lookup(BenderTable *env,const char *name) {Bender v;assert(bender_resolve(env,bender_csymbol(name),&v));return bender_unwrap_function(v);}
static int equal(Bender a,Bender b) {
 if(bender_type(a)!=bender_type(b))return 0;
 if(bender_checktype(a,BENDER_NUMBER)){double x=bender_unwrap_number(a),y=bender_unwrap_number(b);return !memcmp(&x,&y,sizeof x);}return bender_equals(a,b);
}
static void parked(BenderFunction *function,int ordinal) {
 Bender args[]={bender_wrap_number(0),bender_wrap_number(0)};
 BenderFiber *a=bender_fiber(function,128,2,args),*b=bender_fiber(function,128,2,args);
 bender_gcroot(bender_wrap_fiber(a));bender_gcroot(bender_wrap_fiber(b));Bender x,y;
 assert(bender_native_register(function,&nx_801_code));bender_vm.quantum=1;bender_vm.quantum_inherit=ordinal;
 BenderSignal sa=bender_continue(a,bender_wrap_nil(),&x);int remaining=bender_vm.quantum_remaining;
 assert(bender_native_register(function,&nx_821_code));bender_vm.quantum_inherit=ordinal;
 BenderSignal sb=bender_continue(b,bender_wrap_nil(),&y);
 assert(sa==BENDER_SIGNAL_INTERRUPT&&sa==sb&&remaining==bender_vm.quantum_remaining);
 assert(bender_fiber_status(a)==bender_fiber_status(b));assert(a->flags==b->flags&&a->frame==b->frame&&a->stacktop==b->stacktop&&a->stackstart==b->stackstart);
 BenderStackFrame *fa=bender_fiber_frame(a),*fb=bender_fiber_frame(b);
 assert(fa->pc==fb->pc&&fa->func==fb->func&&fa->env==fb->env&&fa->prevframe==fb->prevframe&&fa->flags==fb->flags);
 for(int k=0;k<function->def->slotcount;k++)assert(equal(a->data[a->frame+k],b->data[b->frame+k]));
 uint64_t gc_before=bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR);bender_collect();assert(bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR)>gc_before);
 for(int k=0;k<function->def->slotcount;k++)assert(equal(a->data[a->frame+k],b->data[b->frame+k]));
 bender_vm.quantum=0;assert(bender_native_register(function,&nx_801_code));assert(bender_continue(a,bender_wrap_nil(),&x)==BENDER_SIGNAL_OK);
 assert(bender_native_register(function,&nx_821_code));assert(bender_continue(b,bender_wrap_nil(),&y)==BENDER_SIGNAL_OK);assert(equal(x,y)&&bender_unwrap_number(x)==50);
 bender_gcunroot(bender_wrap_fiber(a));bender_gcunroot(bender_wrap_fiber(b));
}
int main(void) {
 bender_native_work_counters(1); /* AI-authored: the work counters are opt-in since P3h */
 assert(!bender_init());BenderTable *env=bender_core_env(NULL);bender_gcroot(bender_wrap_table(env));
 const char *source="(defn make-captured [limit] (defn captured {:hint {:params [:double :double] :returns :long}} [cr ci] (var zi 0.0) (var zr 0.0) (var i 0) (while (< i limit) (def zr2 (* zr zr)) (def zi2 (* zi zi)) (set zi (+ (* 2.0 (* zr zi)) ci)) (set zr (+ (- zr2 zi2) cr)) (if (> (+ (* zr zr) (* zi zi)) 4.0) (break)) (++ i)) i) captured) (def captured (make-captured 50))";
 assert(!bender_dostring(env,source,"deferred-fiber",NULL));BenderFunction *function=lookup(env,"captured");bender_gcroot(bender_wrap_function(function));
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
 for(int ordinal=1;ordinal<=50;ordinal++)parked(function,ordinal);
 puts("real fiber exact firing polls1..50/status/slots/major-GC/resume parity passed");
#else
 puts("real firing poll park cases unavailable with interrupts disabled; synthetic firing matrix covers publication");
#endif
 bender_deinit();return 0;
}

/* AI-authored noncapturing known-call differential and refusal gates. */
#include "state.h"
#include "fiber.h"
#include <bender-native-known-call.h>
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include KNOWN_CONTROL_C
/* Avoid duplicate generated registration support names, keeping descriptors
 * independent while both use normal registry and ordinary source FuncDefs. */
#define native_init known_candidate_init
#define native_protected_installer known_candidate_installer
#define cfun_executor_register known_candidate_register
#define cfun_executor_stats known_candidate_stats
#define cfun_executor_global_stats known_candidate_global_stats
#define cfun_executor_exit_stat known_candidate_exit_stats
#define native_telemetry_report_all known_candidate_report
#define native_work_profile_path known_candidate_work_path
#define bender_work_report known_candidate_work_report
#define BenderWorkRow KnownWorkRow
#define bender_work_path known_work_path
#define bender_work_json_string known_work_json_string
#include KNOWN_CANDIDATE_C
#undef native_init
#ifdef KNOWN_LOOP_C
#include KNOWN_LOOP_C
#endif

#ifdef KNOWN_LOOKUP_COUNTED
static BenderFunction *collect_target;
static int force_callee_collection,callee_collections;
void known_test_gate(BenderFiber *fiber,int stage,int phase) {
 if (!force_callee_collection || stage!=1 || phase!=0 ||
     bender_fiber_frame(fiber)->func!=collect_target) return;
 force_callee_collection=0;
 int index=fiber->frame;BenderStackFrame *frame=bender_fiber_frame(fiber);
 BenderFunction *function=frame->func;BenderFuncEnv *environment=frame->env;
 Bender arg0=fiber->data[index],arg1=fiber->data[index+1];
 uint64_t before=bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR);
 bender_collect();
 assert(bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR)>before);
 frame=bender_fiber_frame(fiber);
 assert(fiber->frame==index && frame->func==function && frame->env==environment);
 assert(bender_equals(arg0,fiber->data[index])&&bender_equals(arg1,fiber->data[index+1]));
 callee_collections++;
}
#endif

static BenderFunction *lookup(BenderTable *e,const char *name) {
 Bender x;assert(bender_resolve(e,bender_csymbol(name),&x));return bender_unwrap_function(x);
}
static char *read_source(const char *path) {
 FILE *f=fopen(path,"rb");assert(f);fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);
 char *s=malloc((size_t)n+1);assert(s);assert(fread(s,1,(size_t)n,f)==(size_t)n);fclose(f);s[n]=0;return s;
}
static Bender run(BenderFunction *caller,BenderFunction *leaf,int known,int quantum) {
 Bender args[]={bender_wrap_function(leaf),bender_wrap_number(2.25),bender_wrap_number(.5),bender_wrap_number(100)};
 const BenderNativeCode *code=known?&nx_106_code:&nx_6_code;
 caller->def->native_code=code;assert(bender_native_register(caller,code));
 BenderFiber *f=bender_fiber(caller,128,4,args);bender_gcroot(bender_wrap_fiber(f));
 bender_vm.quantum=quantum?1:0;bender_vm.quantum_inherit=quantum;Bender result;BenderSignal signal=bender_continue(f,bender_wrap_nil(),&result);
 int interrupts=0;while(signal==BENDER_SIGNAL_INTERRUPT) {interrupts++;bender_vm.quantum=0;signal=bender_continue(f,bender_wrap_nil(),&result);}
 assert(signal==BENDER_SIGNAL_OK);assert(bender_unwrap_number(result)==10475.0);
 if(quantum)assert(interrupts>0);
 bender_gcunroot(bender_wrap_fiber(f));return result;
}
static void compare_parked(BenderFunction *caller,BenderFunction *leaf,int ordinal) {
 Bender args[]={bender_wrap_function(leaf),bender_wrap_number(2.25),bender_wrap_number(.5),bender_wrap_number(100)};
 BenderFiber *a=bender_fiber(caller,128,4,args),*b=bender_fiber(caller,128,4,args);
 bender_gcroot(bender_wrap_fiber(a));bender_gcroot(bender_wrap_fiber(b));Bender x,y;
 assert(bender_native_register(caller,&nx_6_code));bender_vm.quantum=1;bender_vm.quantum_inherit=ordinal;
 BenderSignal sa=bender_continue(a,bender_wrap_nil(),&x);int remaining=bender_vm.quantum_remaining;
 assert(bender_native_register(caller,&nx_106_code));bender_vm.quantum=1;bender_vm.quantum_inherit=ordinal;
 BenderSignal sb=bender_continue(b,bender_wrap_nil(),&y);
 assert(sa==sb && sa==BENDER_SIGNAL_INTERRUPT && remaining==bender_vm.quantum_remaining);
 assert(a->frame==b->frame && a->stacktop==b->stacktop && a->stackstart==b->stackstart && a->flags==b->flags);
 int index=a->frame;while(index>=BENDER_FRAME_SIZE) {
  BenderStackFrame *fa=(BenderStackFrame *)(a->data+index-BENDER_FRAME_SIZE),*fb=(BenderStackFrame *)(b->data+index-BENDER_FRAME_SIZE);
  assert(fa->func==fb->func && fa->pc==fb->pc && fa->flags==fb->flags && fa->prevframe==fb->prevframe);
  for(int k=0;k<fa->func->def->slotcount;k++)assert(bender_equals(a->data[index+k],b->data[index+k]));
  index=fa->prevframe;
 }
 bender_gcunroot(bender_wrap_fiber(a));bender_gcunroot(bender_wrap_fiber(b));
}
static void refused_gate(BenderFunction *caller,BenderFunction *leaf) {
 Bender args[]={bender_wrap_function(leaf),bender_wrap_number(2.25),bender_wrap_number(.5),bender_wrap_number(100)};
 BenderFiber *f=bender_fiber(caller,128,4,args);bender_gcroot(bender_wrap_fiber(f));
 Bender *slots=f->data+f->frame;slots[0]=bender_wrap_function(leaf);
 bender_fiber_push2(f,bender_wrap_number(1),bender_wrap_number(2));
 uint32_t *callpc=caller->def->bytecode+7,*out=NULL;int oldtop=f->stacktop,oldframe=f->frame;
 uint32_t *saved=bender_fiber_frame(f)->pc;uint64_t known=bender_native_stat(BENDER_NATIVE_STAT_KNOWN_CALLS);
 for(int mode=0;mode<7;mode++) {
  int oldcont=bender_vm.native_continuation,oldflags=f->flags,envs=leaf->def->environments_length;uint32_t flags=leaf->gc.flags;
  int oldmax=leaf->def->max_arity;uint32_t defflags=leaf->def->flags;
  if(mode==0)bender_vm.native_continuation=0;
  if(mode==1)f->flags|=BENDER_FIBER_BREAKPOINT;
  if(mode==2)leaf->gc.flags|=BENDER_FUNCFLAG_TRACE;
  if(mode==3)leaf->def->flags|=BENDER_FUNCDEF_FLAG_VARARG; /* P10 Phase C: profiling no longer refuses */
  if(mode==4)leaf->def->environments_length=1;
  if(mode==5)leaf->def->max_arity++;
  bender_vm.quantum=1;bender_vm.quantum_remaining=9;
  assert(!bender_native_known_call_enter(f,caller->def,bender_wrap_function(leaf),2,mode==6?3:2,callpc,&out));
  assert(f->stacktop==oldtop&&f->frame==oldframe&&bender_fiber_frame(f)->pc==saved&&bender_vm.quantum_remaining==9);
  bender_vm.native_continuation=oldcont;f->flags=oldflags;leaf->gc.flags=flags;leaf->def->environments_length=envs;leaf->def->max_arity=oldmax;leaf->def->flags=defflags;
 }
 assert(known==bender_native_stat(BENDER_NATIVE_STAT_KNOWN_CALLS));
 bender_gcunroot(bender_wrap_fiber(f));bender_vm.quantum=0;
}
/* AI-authored: calls and signatures survive the park and frame transitions.
 * This fixture stays in the exact site-event prefix, so the edge has the
 * same count and still points to the original CALL PC. */
static void profiling_allowed_gate(BenderFunction *caller,BenderFunction *leaf) {
 bender_profile_start();
 /* The C harness enters a new root fiber directly. Prime its caller row,
  * as task dispatch does; calledge recording deliberately never adds one. */
 Bender args[]={bender_wrap_function(leaf),bender_wrap_number(2.25),bender_wrap_number(.5),bender_wrap_number(100)};
 bender_profile_task_call(caller,args,4);
 uint64_t before=bender_native_stat(BENDER_NATIVE_STAT_KNOWN_CALLS);
 uint64_t returns=bender_native_stat(BENDER_NATIVE_STAT_NATIVE_RETURNS);
#ifdef KNOWN_LOOKUP_COUNTED
 collect_target=leaf;force_callee_collection=1;
 int collections=callee_collections;
#endif
 run(caller,leaf,1,2);
#ifdef KNOWN_LOOKUP_COUNTED
 assert(callee_collections==collections+1);
#endif
 assert(bender_native_stat(BENDER_NATIVE_STAT_KNOWN_CALLS)>before);
 assert(bender_native_stat(BENDER_NATIVE_STAT_NATIVE_RETURNS)>returns);
 Bender profile=bender_profile_stop(); /* Flushes the cache before reading. */
 bender_gcroot(profile);
 BenderTable *pt=bender_unwrap_table(profile);
 Bender row=bender_table_get(pt,bender_wrap_pointer(leaf->def));
 assert(bender_checktype(row,BENDER_TABLE));
 BenderTable *entry=bender_unwrap_table(row);
 assert(bender_unwrap_integer(bender_table_get(entry,bender_ckeywordv("calls")))==100);
 assert(bender_unwrap_integer(bender_table_get(entry,bender_ckeywordv("rets")))==(1u<<BENDER_NUMBER));
 Bender signatures=bender_table_get(entry,bender_ckeywordv("signatures"));
 assert(bender_checktype(signatures,BENDER_ARRAY));
 BenderArray *hist=bender_unwrap_array(signatures);
 assert(hist->count==1);
 BenderArray *signature=bender_unwrap_array(hist->data[0]);
 assert(signature->count==2 && bender_unwrap_integer(signature->data[1])==100);
 BenderArray *types=bender_unwrap_array(signature->data[0]);
 assert(types->count==2 && bender_unwrap_integer(types->data[0])==BENDER_NUMBER &&
        bender_unwrap_integer(types->data[1])==BENDER_NUMBER);
 row=bender_table_get(pt,bender_wrap_pointer(caller->def));
 assert(bender_checktype(row,BENDER_TABLE));
 BenderArray *edges=bender_unwrap_array(bender_table_get(bender_unwrap_table(row),bender_ckeywordv("calledges")));
 assert(edges->count>7 && bender_checktype(edges->data[7],BENDER_ARRAY));
 BenderArray *edge=bender_unwrap_array(edges->data[7]);
 assert(edge->count==3 && bender_equals(edge->data[0],bender_wrap_string(leaf->def->name)));
 assert(bender_unwrap_integer(edge->data[1])==100);
 bender_gcunroot(profile);
 printf("known-call profile: 100 calls, 100 signatures, numeric returns, 100 edges at PC 7\n");
}
#if defined(KNOWN_LOOKUP_COUNTED) && defined(KNOWN_LOOP_C)
static void resumed_gate_revalidation(BenderTable *env,BenderFunction *caller) {
 extern uint64_t known_gate_revalidations;
 BenderFunction *loop=lookup(env,"known-loop-leaf");bender_gcroot(bender_wrap_function(loop));
 bender_native_registry_add(&nx_201_code);assert(bender_native_register(loop,&nx_201_code));
 assert(bender_native_register(caller,&nx_106_code));
 Bender args[]={bender_wrap_function(loop),bender_wrap_number(2.25),bender_wrap_number(.5),bender_wrap_number(4)};
 BenderFiber *f=bender_fiber(caller,128,4,args);bender_gcroot(bender_wrap_fiber(f));
 /* First poll is CALL; second is first actual callee backedge. */
 bender_vm.quantum=1;bender_vm.quantum_inherit=2;Bender result;
 assert(bender_continue(f,bender_wrap_nil(),&result)==BENDER_SIGNAL_INTERRUPT);
 assert(bender_fiber_frame(f)->func==loop);
 assert(bender_fiber_frame(f)->pc>=loop->def->bytecode && bender_fiber_frame(f)->pc<loop->def->bytecode+loop->def->bytecode_length);
 uint64_t epoch=bender_vm.native_epoch,branches=known_gate_revalidations;
 /* Distinct leaf was warmed before this resume. The suspended loop returns,
  * then caller invokes this leaf; its prior epoch must trigger gate replay. */
 f->data[ ((BenderStackFrame *)(f->data+f->frame-BENDER_FRAME_SIZE))->prevframe ]=bender_wrap_function(collect_target);
 bender_vm.quantum=0;
 assert(bender_continue(f,bender_wrap_nil(),&result)==BENDER_SIGNAL_OK);
 assert(bender_vm.native_epoch>epoch);
 assert(known_gate_revalidations>branches);
 assert(bender_unwrap_number(result)==35.0);
 printf("callee poll resume advanced epoch and known gate revalidation branch=%" PRIu64 "\n",known_gate_revalidations-branches);
 bender_gcunroot(bender_wrap_fiber(f));bender_gcunroot(bender_wrap_function(loop));
}
#endif
int main(int argc,char **argv) {
 assert(argc==3);bender_native_work_counters(1); /* AI-authored: the work counters are opt-in since P3h */
 assert(!bender_init());BenderTable *env=bender_core_env(NULL);bender_gcroot(bender_wrap_table(env));
 char *source=read_source(argv[1]);assert(!bender_dostring(env,source,argv[1],NULL));free(source);
 source=read_source(argv[2]);assert(!bender_dostring(env,source,argv[2],NULL));free(source);
 BenderFunction *caller=lookup(env,"residual-direct"),*leaf=lookup(env,"residual-add");
 bender_gcroot(bender_wrap_function(caller));bender_gcroot(bender_wrap_function(leaf));
 /* Publish each descriptor ONCE. Caller candidate may be explicitly attached;
  * registry uniqueness is required for callee only. */
 bender_native_registry_add(&nx_1_code);assert(bender_native_register(leaf,&nx_1_code));
 uint64_t start=bender_native_stat(BENDER_NATIVE_STAT_KNOWN_CALLS);
 run(caller,leaf,0,0);assert(bender_native_stat(BENDER_NATIVE_STAT_KNOWN_CALLS)==start);
#ifdef KNOWN_LOOKUP_COUNTED
 extern uint64_t known_lookup_count;uint64_t lookup_before=known_lookup_count;
#endif
 run(caller,leaf,1,0);assert(bender_native_stat(BENDER_NATIVE_STAT_KNOWN_CALLS)==start+100);
#ifdef KNOWN_LOOKUP_COUNTED
 assert(known_lookup_count==lookup_before+1); /* cold first, warm next99 */
#endif
 for(int q=1;q<=4;q++) {Bender a=run(caller,leaf,0,q),b=run(caller,leaf,1,q);assert(bender_equals(a,b));}
 for(int q=1;q<=12;q++)compare_parked(caller,leaf,q);
 refused_gate(caller,leaf);
 profiling_allowed_gate(caller,leaf);
 /* Bytecode-word mutation epochs refuse then recover without
  * accepting a stale warm definition stamp. */
 uint32_t original=leaf->def->bytecode[0];
 leaf->def->bytecode[0]^=0x80;bender_native_invalidate();
 assert(!bender_native_unique_lookup(leaf->def));assert(!bender_native_revalidate(leaf->def));
 leaf->def->bytecode[0]=original;bender_native_invalidate();assert(bender_native_revalidate(leaf->def));
#ifdef KNOWN_LOOKUP_COUNTED
  collect_target=leaf;force_callee_collection=1;
  int collections=callee_collections;
  uint64_t gc_before=bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR);
  run(caller,leaf,1,0);
  assert(callee_collections==collections+1 && bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR)>gc_before);
 printf("callee-frame forced major collection proved cycles=%" PRIu64 "\n",bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR)-gc_before);
#endif
#if defined(KNOWN_LOOKUP_COUNTED) && defined(KNOWN_LOOP_C)
 resumed_gate_revalidation(env,caller);
#endif
 /* Duplicate publication must refuse unique lookup, not pick first. */
 assert(bender_native_unique_lookup(leaf->def)==&nx_1_code);
 bender_native_registry_add(&nx_1_code);assert(!bender_native_unique_lookup(leaf->def));
 uint64_t before=bender_native_stat(BENDER_NATIVE_STAT_KNOWN_CALLS);run(caller,leaf,1,0);assert(before==bender_native_stat(BENDER_NATIVE_STAT_KNOWN_CALLS));
 printf("known-call ordinary baseline=0 candidate=100; interrupt/result/ambiguous gates passed\n");
 bender_deinit();return 0;
}

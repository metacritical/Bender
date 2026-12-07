/* AI-authored actual whole-unit main/callee park-GC and boundary gates. */
#include "state.h"
#include "fiber.h"
#include <bender-native-known-call.h>
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include MAIN_NATIVE_C
static int same(Bender a,Bender b) {if(bender_type(a)!=bender_type(b))return 0;if(bender_checktype(a,BENDER_NUMBER)){double x=bender_unwrap_number(a),y=bender_unwrap_number(b);return !memcmp(&x,&y,sizeof x);}return bender_equals(a,b);}
static void live_main(BenderFunction *mainfn,BenderFunction *callee,int ordinal) {
 BenderFiber *f=bender_fiber(mainfn,128,0,NULL);assert(f);bender_gcroot(bender_wrap_fiber(f));
 Bender *slots=f->data+f->frame;for(int k=0;k<16;k++)slots[k]=bender_wrap_number(k+.25);
 BenderBuffer *out=bender_buffer(0);slots[0]=bender_wrap_buffer(out);slots[1]=bender_wrap_number(16);slots[3]=bender_wrap_number(0);slots[6]=bender_wrap_number(0);slots[7]=bender_wrap_number(0);slots[8]=bender_wrap_number(0);slots[9]=bender_wrap_number(0);
 uint32_t *callpc=mainfn->def->bytecode+50;
 slots[13]=bender_wrap_function(callee);slots[12]=bender_wrap_number(0);
 bender_fiber_push2(f,bender_wrap_number(0),bender_wrap_number(0));
 Bender before[16];memcpy(before,slots,sizeof before);
 uint32_t *next=NULL;bender_vm.quantum=0;
 assert(!bender_native_call_enter(f,bender_wrap_function(callee),2,callpc,&next));
 int enabled=bender_vm.native_main_region;bender_vm.native_main_region=0;
 assert(!bender_native_known_call_enter(f,mainfn->def,bender_wrap_function(callee),2,2,callpc,&next));
 bender_vm.native_main_region=enabled;
 assert(bender_native_known_call_enter(f,mainfn->def,bender_wrap_function(callee),2,2,callpc,&next)==1);
 BenderStackFrame *frame=bender_fiber_frame(f);assert(frame->func==callee);assert(frame->prevframe>=BENDER_FRAME_SIZE);
 int caller_index=frame->prevframe;assert(bender_stack_frame(f->data+caller_index)->func==mainfn);assert(bender_stack_frame(f->data+caller_index)->pc==callpc);
 for(int k=0;k<16;k++)assert(same(before[k],f->data[caller_index+k]));
 bender_vm.quantum=1;bender_vm.quantum_inherit=ordinal;Bender result;
 assert(bender_continue(f,bender_wrap_nil(),&result)==BENDER_SIGNAL_INTERRUPT);
 assert(bender_fiber_frame(f)->func==callee);assert(bender_fiber_status(f)==BENDER_STATUS_USER8);
 for(int k=0;k<16;k++)assert(same(before[k],f->data[caller_index+k]));
 uint64_t gc=bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR);bender_collect();assert(bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR)>gc);
 assert(bender_fiber_frame(f)->func==callee);assert(bender_stack_frame(f->data+caller_index)->func==mainfn);
 for(int k=0;k<16;k++)assert(same(before[k],f->data[caller_index+k]));
 assert(bender_unwrap_buffer(f->data[caller_index])==out);assert(bender_unwrap_function(f->data[caller_index+13])==callee);
 assert(f->stackstart==f->stacktop);
 /* Change the actual shared capture after park: generic resume must reread it
  * rather than use the earlier known-call or region guard value. */
 BenderFuncEnv *capture=callee->envs[0];assert(bender_env_valid(capture));
 Bender *limit=capture->offset>0?capture->as.fiber->data+capture->offset:capture->as.values;
 Bender saved=limit[0];limit[0]=bender_wrap_number(0);
 bender_vm.quantum_inherit=1;
 assert(bender_continue(f,bender_wrap_nil(),&result)==BENDER_SIGNAL_INTERRUPT);
 assert(bender_fiber_frame(f)->func==callee);
 for(int k=0;k<16;k++)assert(same(before[k],f->data[caller_index+k]));
 limit=capture->offset>0?capture->as.fiber->data+capture->offset:capture->as.values;limit[0]=saved;
 bender_gcunroot(bender_wrap_fiber(f));bender_vm.quantum=0;
}
static BenderNativeStep boundary_only(BenderFiber *f,BenderFuncDef *d,uint32_t **pc){(void)f;(void)d;(void)pc;return BENDER_NATIVE_VM;}
static void borim_contract(BenderTable *env) {
 Bender value;assert(!bender_dostring(env,"(asm {:arity 1 :slotcount 1 :bytecode '[(borim 0 0 1) (ret 0)]})","borim-contract",&value));
 BenderFunction *f=bender_unwrap_function(value);bender_gcroot(value);
 uint64_t mask=0;BenderNativeCode code={0};code.execute=boundary_only;code.words=f->def->bytecode;code.region_mask=&mask;code.length=f->def->bytecode_length;code.slotcount=f->def->slotcount;code.arity=f->def->arity;code.min_arity=f->def->min_arity;code.max_arity=f->def->max_arity;code.flags=f->def->flags;code.region_mask_words=1;
 assert(!code.shift_boundary_contract);assert(!bender_native_matches(f->def,&code));assert(!bender_native_register(f,&code));
 code.shift_boundary_contract=1;assert(bender_native_matches(f->def,&code));assert(bender_native_register(f,&code));f->def->native_code=NULL;f->def->native_verified=NULL;
 puts("borim-only descriptor: unflagged attachment refuses, explicit boundary contract accepts");bender_gcunroot(value);
}
/* Each descriptor contains only one shift and ret: borim cannot mask a
 * broken shift gate. The contract is versioned: 0 refuses every shift word,
 * 1 (legacy boundaries) and 2 (masked native shifts) register, and any other
 * value is refused, with or without shift words. Unknown versions and 0 are
 * tried before any registration of the function they describe. */
static const uint32_t unknown_shift_contracts[]={3,4,0x80000000u,UINT32_MAX};
static BenderFunction *contract_descriptor(BenderTable *env,const char *source,BenderNativeCode *code,uint64_t *mask) {
 Bender value;assert(!bender_dostring(env,source,"shift-contract",&value));
 BenderFunction *f=bender_unwrap_function(value);bender_gcroot(value);
 *mask=0;memset(code,0,sizeof *code);code->execute=boundary_only;
 code->words=f->def->bytecode;code->region_mask=mask;code->length=f->def->bytecode_length;
 code->slotcount=f->def->slotcount;code->arity=f->def->arity;code->min_arity=f->def->min_arity;
 code->max_arity=f->def->max_arity;code->flags=f->def->flags;code->region_mask_words=1;
 return f;
}
static void contract_refused(BenderFunction *f,BenderNativeCode *code,uint32_t version) {
 code->shift_boundary_contract=version;assert(!bender_native_matches(f->def,code));
 assert(!bender_native_register(f,code));assert(!f->def->native_code);
}
static void contract_registers(BenderFunction *f,BenderNativeCode *code,uint32_t version) {
 code->shift_boundary_contract=version;assert(bender_native_matches(f->def,code));
 assert(bender_native_register(f,code));assert(f->def->native_code==code);
 f->def->native_code=NULL;f->def->native_verified=NULL;
}
static void shift_contracts(BenderTable *env) {
 const char *sources[]={
  "(asm {:arity 2 :slotcount 3 :bytecode '[(sl 2 0 1) (ret 2)]})",
  "(asm {:arity 2 :slotcount 3 :bytecode '[(sr 2 0 1) (ret 2)]})",
  "(asm {:arity 2 :slotcount 3 :bytecode '[(sru 2 0 1) (ret 2)]})",
  "(asm {:arity 1 :slotcount 2 :bytecode '[(slim 1 0 1) (ret 1)]})",
  "(asm {:arity 1 :slotcount 2 :bytecode '[(srim 1 0 1) (ret 1)]})",
  "(asm {:arity 1 :slotcount 2 :bytecode '[(sruim 1 0 1) (ret 1)]})"
 };
 const unsigned nunknown=sizeof unknown_shift_contracts/sizeof *unknown_shift_contracts;
 for (unsigned i=0;i<sizeof sources/sizeof *sources;i++) {
  uint64_t mask;BenderNativeCode code;BenderFunction *f=contract_descriptor(env,sources[i],&code,&mask);
  contract_refused(f,&code,0);
  for (unsigned u=0;u<nunknown;u++) contract_refused(f,&code,unknown_shift_contracts[u]);
  contract_registers(f,&code,1);contract_registers(f,&code,2);
  assert(bender_gcunroot(bender_wrap_function(f)));
 }
 /* A shift-free descriptor needs no contract, yet an unknown one still refuses. */
 uint64_t mask;BenderNativeCode code;
 BenderFunction *f=contract_descriptor(env,"(asm {:arity 2 :slotcount 3 :bytecode '[(add 2 0 1) (ret 2)]})",&code,&mask);
 for (unsigned u=0;u<nunknown;u++) contract_refused(f,&code,unknown_shift_contracts[u]);
 contract_registers(f,&code,0);contract_registers(f,&code,1);contract_registers(f,&code,2);
 assert(bender_gcunroot(bender_wrap_function(f)));
 puts("six shift-only descriptors: contract 0 and unknown versions refuse, 1 and 2 register; unknown refuses without shifts");
}
static void needsenv_refusal(BenderTable *env,BenderFunction *mainfn) {
 Bender value;const char *source="(fn [a b] (var local a) (def inner (fn [] local)) (+ (inner) b))";
 assert(!bender_dostring(env,source,"needsenv-refusal",&value));
 BenderFunction *callee=bender_unwrap_function(value);bender_gcroot(value);
 assert(callee->def->flags & BENDER_FUNCDEF_FLAG_NEEDSENV);
 assert(callee->def->defs_length>0);
 BenderFiber *f=bender_fiber(mainfn,128,0,NULL);bender_gcroot(bender_wrap_fiber(f));
 Bender *slots=f->data+f->frame;for(int k=0;k<16;k++)slots[k]=bender_wrap_number(k+.25);
 slots[13]=value;bender_fiber_push2(f,bender_wrap_number(2),bender_wrap_number(3));
 Bender snapshot[16];memcpy(snapshot,slots,sizeof snapshot);
 int frame=f->frame,top=f->stacktop,start=f->stackstart;uint32_t flags=f->flags;
 uint32_t *saved=bender_fiber_frame(f)->pc,*out=NULL;
 uint64_t known=bender_native_stat(BENDER_NATIVE_STAT_KNOWN_CALLS);
 bender_vm.quantum=1;bender_vm.quantum_remaining=7;
 assert(!bender_native_matches(callee->def,&nx_1_code));
 assert(!bender_native_known_call_enter(f,mainfn->def,value,2,2,mainfn->def->bytecode+50,&out));
 assert(f->frame==frame&&f->stacktop==top&&f->stackstart==start&&f->flags==flags&&bender_fiber_frame(f)->pc==saved);
 assert(bender_vm.quantum_remaining==7&&known==bender_native_stat(BENDER_NATIVE_STAT_KNOWN_CALLS));
 for(int k=0;k<16;k++)assert(same(snapshot[k],f->data[f->frame+k]));
 assert(bender_unwrap_number(f->data[start])==2&&bender_unwrap_number(f->data[start+1])==3);
 printf("NEEDSENV callee flags=%08x defs=%d known-site refusal exact-state passed\n",(unsigned)callee->def->flags,callee->def->defs_length);
 bender_vm.quantum=0;bender_gcunroot(bender_wrap_fiber(f));bender_gcunroot(value);
}
static void divide_reentry(BenderFunction *mainfn) {
 BenderFiber *f=bender_fiber(mainfn,128,0,NULL);bender_gcroot(bender_wrap_fiber(f));
 Bender *s=f->data+f->frame;for(int k=0;k<16;k++)s[k]=bender_wrap_number(0);
 s[0]=bender_wrap_buffer(bender_buffer(0));s[1]=bender_wrap_number(16);s[9]=bender_wrap_number(0);s[12]=bender_wrap_number(4);
 uint32_t *pc=mainfn->def->bytecode+44;
 assert(nx_2(f,mainfn->def,&pc)==BENDER_NATIVE_VM&&pc==mainfn->def->bytecode+44);
 bender_fiber_frame(f)->pc=pc;bender_vm.quantum=1;bender_vm.quantum_inherit=1;Bender result;
 assert(bender_continue(f,bender_wrap_nil(),&result)==BENDER_SIGNAL_INTERRUPT);
 assert(bender_fiber_frame(f)->pc==mainfn->def->bytecode+50);
 assert(bender_unwrap_number(f->data[f->frame+11])==0.25);
 assert(bender_unwrap_number(f->data[f->frame+12])==-1.25);
 assert(f->stacktop-f->stackstart==2);bender_collect();
 bender_gcunroot(bender_wrap_fiber(f));bender_vm.quantum=0;
}
/* Compare the real generated divide boundary against VM-only resume, including
 * NaN payloads, signed zero and infinities. */
static void divide_exact_bits(BenderFunction *mainfn) {
 const uint64_t values[]={0,UINT64_C(0x8000000000000000),UINT64_C(0x3ff0000000000000),UINT64_C(0xbff0000000000000),UINT64_C(0x7ff0000000000000),UINT64_C(0xfff0000000000000),UINT64_C(0x7ff8000000000001),UINT64_C(0xfff8000000000022)};
 for(unsigned i=0;i<sizeof(values)/sizeof(*values);i++) for(unsigned j=0;j<sizeof(values)/sizeof(*values);j++) {
  BenderFiber *f[2]; double a,b; memcpy(&a,&values[i],8);memcpy(&b,&values[j],8);
  for(int n=0;n<2;n++) {f[n]=bender_fiber(mainfn,128,0,NULL);bender_gcroot(bender_wrap_fiber(f[n]));
   Bender *s=f[n]->data+f[n]->frame;for(int k=0;k<16;k++)s[k]=bender_wrap_number(0);
   s[0]=bender_wrap_buffer(bender_buffer(0));s[1]=bender_wrap_number(16);s[9]=bender_wrap_number(a);s[12]=bender_wrap_number(b);
   uint32_t *pc=mainfn->def->bytecode+44;
   if(n) assert(nx_2(f[n],mainfn->def,&pc)==BENDER_NATIVE_VM && pc==mainfn->def->bytecode+44);
   bender_fiber_frame(f[n])->pc=pc;bender_vm.quantum=1;bender_vm.quantum_inherit=1;Bender result;
   assert(bender_continue(f[n],bender_wrap_nil(),&result)==BENDER_SIGNAL_INTERRUPT);
   assert(bender_fiber_frame(f[n])->pc==mainfn->def->bytecode+50);
  }
  for(int k=1;k<16;k++) assert(same(f[0]->data[f[0]->frame+k],f[1]->data[f[1]->frame+k]));
  bender_gcunroot(bender_wrap_fiber(f[0]));bender_gcunroot(bender_wrap_fiber(f[1]));bender_vm.quantum=0;
 }
 puts("main-region divide boundary exact VM bits passed");
}
static void append_reentry(BenderFunction *mainfn,BenderFunction *callee) {
 BenderFiber *f=bender_fiber(mainfn,128,0,NULL);bender_gcroot(bender_wrap_fiber(f));
 Bender *s=f->data+f->frame;for(int k=0;k<16;k++)s[k]=bender_wrap_number(0);
 BenderBuffer *out=bender_buffer(0);s[0]=bender_wrap_buffer(out);s[1]=bender_wrap_number(1);s[6]=bender_wrap_number(255);s[8]=bender_wrap_number(8);s[9]=bender_wrap_number(0);s[7]=bender_wrap_number(0);s[13]=bender_wrap_function(callee);
 bender_fiber_frame(f)->pc=mainfn->def->bytecode+58;uint32_t *pc=mainfn->def->bytecode+58;
 int signal=nx_2(f,mainfn->def,&pc);assert(signal==BENDER_NATIVE_VM&&pc==mainfn->def->bytecode+60);
 bender_fiber_frame(f)->pc=pc;assert(f->stacktop-f->stackstart==2);
 bender_vm.quantum=1;bender_vm.quantum_inherit=1;Bender result;
 assert(bender_continue(f,bender_wrap_nil(),&result)==BENDER_SIGNAL_INTERRUPT);
 assert(bender_fiber_frame(f)->pc==mainfn->def->bytecode+60);assert(out->count==0);
 bender_vm.quantum_inherit=2;
 assert(bender_continue(f,bender_wrap_nil(),&result)==BENDER_SIGNAL_INTERRUPT);
 assert(bender_fiber_frame(f)->pc==mainfn->def->bytecode+64);
 assert(out->count==1&&out->data[0]==255);assert(f->stackstart==f->stacktop);
 assert(bender_unwrap_buffer(f->data[f->frame])==out);
 bender_collect();assert(out->count==1&&out->data[0]==255);
 bender_gcunroot(bender_wrap_fiber(f));bender_vm.quantum=0;
}
static void operation_boundaries(BenderFunction *mainfn) {
 Bender raw[BENDER_FRAME_SIZE+16];BenderFiber f={0};f.data=raw;f.frame=BENDER_FRAME_SIZE;
 Bender *s=raw+BENDER_FRAME_SIZE;
 double values[]={-1,0,127,1073741824.0,1073741825.0,0.5,2147483648.0,1073741823.0};
 for(int pc=47;pc<=54;pc+=7)for(int v=0;v<9;v++) {
  for(int k=0;k<16;k++)s[k]=bender_wrap_number(k+.25);
  s[6]=v==8?bender_wrap_nil():bender_wrap_number(values[v]);
  uint32_t *next=mainfn->def->bytecode+pc;Bender before=s[6];
  int result=nx_2(&f,mainfn->def,&next);assert(result==BENDER_NATIVE_VM);
  int invalid=v==8||v==5||v==6||(pc==47&&(v==0||v==3||v==4));
  if(invalid){assert(next==mainfn->def->bytecode+pc);assert(same(before,s[6]));}
 }
 uint32_t *next=mainfn->def->bytecode+69;
 assert(nx_2(&f,mainfn->def,&next)==BENDER_NATIVE_VM&&next==mainfn->def->bytecode+69);
}
static BenderFunction *resolve(BenderTable *env,const char *name){Bender v;assert(bender_resolve(env,bender_csymbol(name),&v));return bender_unwrap_function(v);}
int main(int argc,char **argv) {
 assert(argc==2);bender_native_work_counters(1); /* AI-authored: the work counters are opt-in since P3h */
 assert(!bender_init());assert(bender_vm.native_main_region);BenderTable *env=bender_core_env(NULL);bender_gcroot(bender_wrap_table(env));
 FILE *fp=fopen(argv[1],"rb");assert(fp);fseek(fp,0,SEEK_END);long size=ftell(fp);rewind(fp);char *s=malloc((size_t)size+1);assert(s);assert(fread(s,1,(size_t)size,fp)==(size_t)size);fclose(fp);s[size]=0;char *end=strstr(s,"(os/exit");assert(end);*end=0;char *unit=malloc((size_t)size+128);assert(unit);sprintf(unit,"(do %s (tuple main mandel-iter))",s);Bender loaded;assert(!bender_dostring(env,unit,argv[1],&loaded));free(unit);free(s);
 const Bender *exports=bender_unwrap_tuple(loaded);BenderFunction *mainfn=bender_unwrap_function(exports[0]),*callee=bender_unwrap_function(exports[1]);bender_gcroot(bender_wrap_function(mainfn));bender_gcroot(bender_wrap_function(callee));native_init(env);
 shift_contracts(env);
 assert(mainfn->def->bytecode_length==79);
 BenderNativeCode unmarked=nx_2_code;unmarked.shift_boundary_contract=0;assert(!bender_native_matches(mainfn->def,&unmarked));assert(!bender_native_register(mainfn,&unmarked));
 /* The boxed main region stamps the legacy contract; unknown versions refuse. */
 assert(nx_2_code.shift_boundary_contract==1);unmarked.shift_boundary_contract=3;assert(!bender_native_matches(mainfn->def,&unmarked));assert(!bender_native_register(mainfn,&unmarked));
 assert(bender_native_register(mainfn,&nx_2_code));assert(bender_native_register(callee,&nx_1_code));
 printf("frozen callee descriptor flags=%08x NEEDSENV=%d HASENVS=%d envs=%d\n",(unsigned)nx_1_code.flags,!!(callee->def->flags&BENDER_FUNCDEF_FLAG_NEEDSENV),!!(callee->def->flags&BENDER_FUNCDEF_FLAG_HASENVS),callee->def->environments_length);
 assert(!(callee->def->flags&BENDER_FUNCDEF_FLAG_NEEDSENV)&&callee->def->environments_length==1);
 needsenv_refusal(env,mainfn);
 borim_contract(env);
 operation_boundaries(mainfn);
 assert(bender_native_matches(mainfn->def,&nx_2_code));
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
 for(int ordinal=1;ordinal<=50;ordinal++)live_main(mainfn,callee,ordinal);
 append_reentry(mainfn,callee);
 divide_reentry(mainfn);divide_exact_bits(mainfn);
#endif
 puts("captured callee parked1..50: main roots0..15, pending args, major-GC, public/off refusal passed");bender_deinit();return 0;
}

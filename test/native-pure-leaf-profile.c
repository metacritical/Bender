/* AI-authored logical observation regression against actual generated wrapper.
 * Uses existing profiler entrypoints only for test control; no body replay. */
#define main domain_regression_main
#include "native-pure-leaf-wrapper.c"
#undef main
extern void bender_profile_start(void);
extern Bender bender_profile_stop(void);
static int strict_entered, strict_after;
static Bender strict_probe(int32_t argc,Bender *argv) {
 (void)argc;(void)argv;
 assert(bender_vm.fiber && bender_vm.fiber->heap_strict);
 strict_entered++;
 Bender values[2]={bender_wrap_integer(7),bender_wrap_integer(2)};
 Bender value=n_guard_1_wrapper(2,values);
 strict_after++;
 return value;
}

int main(int argc,char **argv) {
 assert(argc==2);bender_init();
 BenderTable *env=bender_core_env(NULL);bender_gcroot(bender_wrap_table(env));
 char source[8192];FILE *file=fopen(argv[1],"rb");assert(file);
 size_t n=fread(source,1,sizeof(source)-1,file);fclose(file);source[n]=0;
 char *nl=strchr(source,'\n');assert(nl);nl[1]=0;
 Bender out;assert(!bender_dostring(env,source,argv[1],&out));
 Bender original;bender_resolve(env,bender_csymbol("half"),&original);
 BenderFunction *f=bender_unwrap_function(original);
 Bender installed=call(env,bender_wrap_cfunction(n_guard_1_install),1,&original,0);
 Bender args[2]={bender_wrap_integer(7),bender_wrap_integer(2)};
 assert(!bender_vm.profile_table);
 call(env,installed,2,args,0);
 assert(!bender_vm.profile_table); /* Disabled stays disabled. */
 unsigned long long hits=n_guard_1_hits, fallback=n_guard_1_fallbacks;
 if(getenv("STRICT_PROFILE")) {
  bender_profile_start();args[0]=bender_wrap_integer(-7);
  if(!getenv("COLD_STRICT_PROFILE")) assert(bender_unwrap_integer(call(env,installed,2,args,0))==-4);
  else { /* Create return-only entry without a boxed invocation. */
    bender_profile_stop();
    bender_profile_start();
  }
  if(!getenv("COLD_STRICT_PROFILE")) {
  Bender existing=bender_table_rawget(bender_vm.profile_table,bender_wrap_pointer(f->def));
  assert(bender_checktype(existing,BENDER_TABLE));
  BenderTable *prior=bender_unwrap_table(existing);
  Bender signatures=bender_table_get(prior,bender_ckeywordv("signatures"));
  assert(bender_checktype(signatures,BENDER_ARRAY) && !bender_unwrap_array(signatures)->count);
  uint32_t owner=0;int mixed=0,old=0;
  int slab=bender_gc_page_info(bender_unwrap_array(signatures),&owner,&mixed,&old);
  printf("strict-before histogram-slab=%d owner=%u mixed=%d old=%d calls=0\n",slab,owner,mixed,old);fflush(stdout);
  }
  bender_def(env,"strict-probe",bender_wrap_cfunction(strict_probe),NULL);
  Bender state=eval(env,"(do (def p (proc/spawn-isolated (fn [] (strict-probe)))) "
     "(ev/sleep 0.02) (assert (not (proc/alive? p))) [:settled (proc/exit-reason p)])");
  assert(bender_checktype(state,BENDER_TUPLE));
  const Bender *settled=bender_unwrap_tuple(state);
  assert(bender_equals(settled[0],bender_ckeywordv("settled")));
  bender_eprintf("strict-process-exit-reason=%v\n",settled[1]);
  printf("strict-after entered=%d after=%d raw-delta=%llu fallback-delta=%llu\n",strict_entered,strict_after,n_guard_1_hits-hits,n_guard_1_fallbacks-fallback);fflush(stdout);
  assert(strict_entered==1 && strict_after==1);
  Bender observed=bender_profile_stop();bender_gcroot(observed);
  Bender row=bender_table_rawget(bender_unwrap_table(observed),bender_wrap_pointer(f->def));
  assert(bender_checktype(row,BENDER_TABLE));
  BenderTable *re=bender_unwrap_table(row);
  assert(bender_unwrap_integer(bender_table_get(re,bender_ckeywordv("calls")))==1);
  BenderArray *hist=bender_unwrap_array(bender_table_get(re,bender_ckeywordv("signatures")));
  assert(hist->count==1);
  BenderArray *sample=bender_unwrap_array(hist->data[0]);
  assert(!(sample->gc.flags&BENDER_MEM_ISOLATED));
  assert(!(bender_unwrap_array(sample->data[0])->gc.flags&BENDER_MEM_ISOLATED));
  assert(bender_unwrap_integer(bender_table_get(re,bender_ckeywordv("rets")))==1);
  bender_deinit();return 0;
 }
 bender_profile_start();
 for(int i=0;i<500;i++) assert(bender_unwrap_integer(call(env,installed,2,args,0))==3);
 Bender table=bender_profile_stop();bender_gcroot(table);
 Bender entry=bender_table_rawget(bender_unwrap_table(table),bender_wrap_pointer(f->def));
 assert(bender_checktype(entry,BENDER_TABLE));
 BenderTable *e=bender_unwrap_table(entry);
 assert(bender_equals(bender_table_get(e,bender_ckeywordv("func")),original));
 assert(bender_unwrap_integer(bender_table_get(e,bender_ckeywordv("calls")))==500);
 BenderArray *params=bender_unwrap_array(bender_table_get(e,bender_ckeywordv("params")));
 assert(bender_unwrap_integer(params->data[0])==1 && bender_unwrap_integer(params->data[1])==1);
 assert(bender_unwrap_integer(bender_table_get(e,bender_ckeywordv("rets")))==1);
 assert(n_guard_1_hits==hits+500 && n_guard_1_fallbacks==fallback);
 /* Refusal retains existing bender_call return-only observation, not a
  * synthetic second logical call or fabricated interpreter-entry event. */
 bender_profile_start();args[0]=bender_wrap_integer(-7);
 assert(bender_unwrap_integer(call(env,installed,2,args,0))==-4);
 table=bender_profile_stop();bender_gcroot(table);
 entry=bender_table_rawget(bender_unwrap_table(table),bender_wrap_pointer(f->def));
 assert(bender_checktype(entry,BENDER_TABLE));e=bender_unwrap_table(entry);
 assert(bender_unwrap_integer(bender_table_get(e,bender_ckeywordv("calls")))==0);
 assert(bender_unwrap_integer(bender_table_get(e,bender_ckeywordv("rets")))==1);
 assert(n_guard_1_hits==hits+500 && n_guard_1_fallbacks==fallback+1);
 assert(!bender_vm.profile_table);
 puts("native leaf logical profile: off/500 original calls/fallback return-only passed");
 bender_deinit();return 0;
}

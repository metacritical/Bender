/* AI-authored deterministic observation-panic restoration test. The opt-in
 * runtime seam executes only in this test build; it never replaces stores. */
#define main domain_regression_main
#include "native-pure-leaf-wrapper.c"
#undef main
extern void bender_profile_start(void);
extern Bender bender_profile_stop(void);
static int inject, hidden, rethrows;
static Bender payload;
void bender_native_leaf_observe_test(void) {
 assert(!bender_vm.fiber && !bender_vm.gc_alloc_ctx && bender_vm.gc_suspend>0);
 hidden++;
 if(inject) bender_signalv(BENDER_SIGNAL_ERROR,payload);
}
static BenderSignal catch_wrapper(BenderTryState *state,Bender *args) {
 BenderSignal signal=bender_try(state);
 if(!signal)n_guard_1_wrapper(2,args);
 return signal;
}
static Bender run_probe(int32_t argc,Bender *argv) {
 (void)argc;(void)argv;
 BenderFiber *fiber=bender_vm.fiber,*root=bender_vm.root_fiber;
 BenderFiber *saved_alloc=bender_vm.gc_alloc_ctx;
 bender_vm.gc_alloc_ctx=fiber;
 int lock=bender_gclock();int nested=bender_vm.gc_suspend;
 int stackn=bender_vm.stackn,coerce=bender_vm.coerce_error;
 void *signalbuf=bender_vm.signal_buf;Bender *returnreg=bender_vm.return_reg;
 Bender args[2]={bender_wrap_integer(7),bender_wrap_integer(2)};
 unsigned long long hits=n_guard_1_hits,fallbacks=n_guard_1_fallbacks;
 BenderTryState outer;
 BenderSignal signal=catch_wrapper(&outer,args);
 assert(signal==BENDER_SIGNAL_ERROR && bender_equals(outer.payload,payload));
 /* The inner observer restored to this outer try before rethrowing once. */
 assert(bender_vm.fiber==fiber && bender_vm.root_fiber==root);
 assert(bender_vm.gc_alloc_ctx==fiber && bender_vm.gc_suspend==nested);
 assert(bender_vm.signal_buf==&outer.buf && bender_vm.return_reg==&outer.payload);
 assert(bender_vm.stackn==stackn+1);
 assert(n_guard_1_hits==hits+1 && n_guard_1_fallbacks==fallbacks && hidden==1);
 rethrows++;
 bender_restore(&outer);
 assert(bender_vm.stackn==stackn && bender_vm.coerce_error==coerce);
 assert((void*)bender_vm.signal_buf==signalbuf && bender_vm.return_reg==returnreg);
 assert(bender_vm.fiber==fiber && bender_vm.gc_alloc_ctx==fiber && bender_vm.gc_suspend==nested);
 bender_vm.gc_alloc_ctx=saved_alloc;bender_gcunlock(lock);
 return bender_wrap_boolean(1);
}
int main(int argc,char **argv) {
 assert(argc==2);bender_init();BenderTable *env=bender_core_env(NULL);
 bender_gcroot(bender_wrap_table(env));
 char source[8192];FILE *f=fopen(argv[1],"rb");assert(f);
 size_t n=fread(source,1,sizeof(source)-1,f);fclose(f);source[n]=0;
 char *nl=strchr(source,'\n');assert(nl);nl[1]=0;
 Bender out;assert(!bender_dostring(env,source,argv[1],&out));
 Bender original;bender_resolve(env,bender_csymbol("half"),&original);
 call(env,bender_wrap_cfunction(n_guard_1_install),1,&original,0);
 payload=bender_ckeywordv("observe-injected");inject=1;
 bender_profile_start();
 bender_def(env,"restore-probe",bender_wrap_cfunction(run_probe),NULL);
 Bender result=eval(env,"(restore-probe)");assert(bender_unwrap_boolean(result));
 assert(rethrows==1 && hidden==1);bender_profile_stop();
 puts("observe restoration: nested lock/context/signal/rethrow-once passed");
 bender_deinit();return 0;
}

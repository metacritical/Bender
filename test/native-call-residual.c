/* AI-authored Phase 4 residual-call benchmark driver. */
#include "state.h"
#include "fiber.h"
#include <bender-native-private.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <limits.h>

#ifndef RESIDUAL_NATIVE_C
#error RESIDUAL_NATIVE_C required
#endif
#ifndef BENDER_NATIVE_TELEMETRY
#error Explicit telemetry setting required
#endif
#if !defined(BENDER_NATIVE_PRIVATE_CALLS) || BENDER_NATIVE_PRIVATE_CALLS != 1
#error Private calls required
#endif
#if defined(__FAST_MATH__)
#error Strict floating point required
#endif
#pragma STDC FP_CONTRACT OFF

static BenderFunction *targets[6];
static const char *names[6] = {"residual-add","residual-mul","residual-edge","residual-light","residual-rich","residual-direct"};
static const char *cases[3] = {"light","rich","direct"};
static int selected;
static void die(const char *s) { fprintf(stderr,"native-call-residual: %s\n",s); exit(1); }
static void req(int x,const char *s) { if (!x) die(s); }
static uint64_t bits(double x) { uint64_t u; memcpy(&u,&x,8); return u; }
static uint64_t now_ns(void) { struct timespec t; req(!clock_gettime(CLOCK_MONOTONIC,&t),"clock failed"); return (uint64_t)t.tv_sec*UINT64_C(1000000000)+(uint64_t)t.tv_nsec; }
static int parse_i(const char *s) { char *e; long x=strtol(s,&e,10); req(e!=s&&!*e&&x>0&&x<=1000000000,"invalid positive integer"); return (int)x; }
static char *source_read(const char *p) { FILE *f=fopen(p,"rb"); req(f != NULL,"open source"); req(!fseek(f,0,SEEK_END),"seek source"); long n=ftell(f); req(n>=0&&n<INT_MAX,"source size"); rewind(f); char *s=malloc((size_t)n+1); req(s&&fread(s,1,(size_t)n,f)==(size_t)n,"read source"); fclose(f); s[n]=0; return s; }
static BenderFunction *lookup(BenderTable *e,const char *n) { Bender v; req(bender_resolve(e,bender_csymbol(n),&v),"missing source binding"); req(bender_checktype(v,BENDER_FUNCTION),"binding not function"); return bender_unwrap_function(v); }

#if RESIDUAL_ATTRIBUTION
extern uint64_t residual_match_count, residual_verify_count;
static uint64_t hook_prepare, hook_args, hook_take;
static void residual_hook(BenderFiber *f,BenderFuncDef *d,int kind,int pc) {
    int k=-1; for(int i=0;i<6;i++) if(targets[i]&&targets[i]->def==d) k=i;
    req(k>=0,"hook descriptor is not actual source definition");
    req(f && bender_fiber_frame(f) && bender_fiber_frame(f)->func==targets[k],"hook frame/source mismatch");
    if(kind==0) { req(k==2&&pc==1,"prepare hook mismatch"); hook_prepare++; }
    else if(kind==1) { req((k==0||k==1)&&pc==0,"args hook mismatch"); hook_args++; }
    else { req(k==2&&pc==3,"take hook mismatch"); hook_take++; }
}
#define BENDER_NATIVE_PRIVATE_PREPARE_HOOK(pc) residual_hook(f,d,0,pc)
#define BENDER_NATIVE_PRIVATE_ARGS_HOOK(pc) residual_hook(f,d,1,pc)
#define BENDER_NATIVE_PRIVATE_TAKE_HOOK(pc) residual_hook(f,d,2,pc)
#endif
#include RESIDUAL_NATIVE_C

static const BenderNativeCode *codes[6] = {&nx_1_code,&nx_2_code,&nx_3_code,&nx_4_code,&nx_5_code,&nx_6_code};
static void identity(int k) {
 BenderFuncDef *d=targets[k]->def; const BenderNativeCode *c = codes[k];
 req(d->arity==c->arity&&d->min_arity==c->min_arity&&d->max_arity==c->max_arity,"arity mismatch");
 req(d->flags==c->flags&&d->bytecode_length==c->length&&d->slotcount==c->slotcount,"descriptor shape mismatch");
 req(!memcmp(d->bytecode,c->words,(size_t)c->length*sizeof(uint32_t))&&bender_native_matches(d,c),"descriptor/source mismatch");
}
static double oracle(const char *which,int n) {
 if(!strcmp(which,"light") || !strcmp(which,"direct")) return (double)n*n+4.75*(double)n;
 /* Independent integer dyadic oracle, all values scaled by 64. */
 int64_t total=0,carry=0;
 for(int i=0,lane=0;i<n;i++,lane=(lane+1)&7) {
   int64_t x=72+16*lane;
   int64_t y=x+carry+224+(lane<4?32:-16);
   int64_t second=160+y/4;
   carry=(second<256)?16:32;
   total+=second+x;
 }
 return (double)total/64.0;
}
static double call(BenderFiber *f,BenderFunction *caller,int argc,Bender *args,uint64_t expect) {
 req(bender_fiber_reset(f,caller,argc,args)==f,"fiber reset failed"); Bender r; req(bender_continue(f,bender_wrap_nil(),&r)==BENDER_SIGNAL_OK,"call failed"); req(bender_checktype(r,BENDER_NUMBER),"non-number result"); double x=bender_unwrap_number(r); req(bits(x)==expect,"result bits mismatch"); return x;
}
int main(int argc,char **argv) {
 req(argc==6,"usage: <light|rich|direct> <public|private|interpreter> <iterations> <reps> <source>");
 selected=-1; for(int i=0;i<3;i++) if(!strcmp(argv[1],cases[i])) selected=i; req(selected>=0,"bad case");
 int priv=!strcmp(argv[2],"private"), native=strcmp(argv[2],"interpreter")!=0; req(priv||!strcmp(argv[2],"public")||!native,"bad mode"); int n=parse_i(argv[3]), reps=parse_i(argv[4]);
 const char *p=getenv("PREFLIGHT_ONLY"); req(!p||!strcmp(p,"0")||!strcmp(p,"1"),"PREFLIGHT_ONLY must be 0 or 1"); int pre=p&&!*((p)+1)&&*p=='1';
 bender_native_work_counters(1); bender_init(); bender_native_private_set_enabled(0);
 req(!bender_native_registry_count() && !bender_vm.native_possible, "startup native state");
 req(bender_vm.native_continuation && !bender_vm.profile_table && !bender_native_force_deopt && !bender_native_s4, "runtime policy");
 bender_vm.quantum=bender_vm.quantum_inherit=bender_vm.quantum_remaining=0;
 uint64_t fpcr; __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr)); req(!fpcr,"unexpected FPCR");
 BenderTable *env=bender_core_env(NULL); bender_gcroot(bender_wrap_table(env)); char *src=source_read(argv[5]); req(bender_dostring(env,src,argv[5],NULL)==BENDER_SIGNAL_OK,"source load failed"); free(src);
 for(int i=0;i<6;i++){ targets[i]=lookup(env,names[i]); bender_gcroot(bender_wrap_function(targets[i])); req(!targets[i]->def->native_code,"eager attachment"); identity(i); }
 if(native) native_init(env); bender_native_private_set_enabled(priv);
 for(int i=0;i<6;i++) req(lookup(env,names[i])==targets[i],"source binding changed");
 double expected=oracle(argv[1],n); Bender args[6]; memset(args,0,sizeof args);
 BenderFunction *caller=targets[selected==0?3:selected==1?4:5];
 if(selected==0){ args[0]=bender_wrap_function(targets[2]); args[1]=bender_wrap_function(targets[0]); args[2]=bender_wrap_number(2.25); args[3]=bender_wrap_number(.5); args[4]=bender_wrap_integer(n); }
 else if(selected==1){ args[0]=bender_wrap_function(targets[2]); args[1]=bender_wrap_function(targets[0]); args[2]=bender_wrap_function(targets[1]); args[3]=bender_wrap_number(2.25); args[4]=bender_wrap_number(.5); args[5]=bender_wrap_integer(n); }
 else { args[0]=bender_wrap_function(targets[0]); args[1]=bender_wrap_number(2.25); args[2]=bender_wrap_number(.5); args[3]=bender_wrap_integer(n); }
 int call_argc = selected==1 ? 6 : (selected==0 ? 5 : 4);
 BenderFiber *f=bender_fiber(caller,128,call_argc,args); req(f!=NULL,"fiber allocation failed"); bender_gcroot(bender_wrap_fiber(f));
 double result=call(f,caller,call_argc,args,bits(expected)); call(f,caller,call_argc,args,bits(expected));
#if RESIDUAL_ATTRIBUTION
 uint64_t hp=hook_prepare, ha=hook_args, ht=hook_take;
 uint64_t bm=residual_match_count, bv=residual_verify_count;
 uint64_t bc=bender_vm.native_continuations, br=bender_vm.native_returns;
 uint64_t bi=bender_vm.native_interp_calls, bd=bender_vm.native_interp_dispatches, be=bender_vm.native_vm_exits;
#endif
 double checksum=0; uint64_t elapsed=0;
 if(pre) checksum=expected*(double)reps;
 else {
#if !RESIDUAL_ATTRIBUTION
  uint64_t start=now_ns();
#endif
  for(int i=0;i<reps;i++) checksum+=call(f,caller,call_argc,args,bits(expected));
#if !RESIDUAL_ATTRIBUTION
  elapsed=now_ns()-start;
#endif
 }
 req(bits(checksum)==bits(expected*(double)reps),"checksum mismatch");
#if RESIDUAL_ATTRIBUTION
 uint64_t mc=residual_match_count-bm, vc=residual_verify_count-bv;
#endif
 unsigned attached=0;
 for(int i=0;i<6;i++) {
  req(lookup(env,names[i])==targets[i],"source binding replaced");
  BenderNativeCode const *code=targets[i]->def->native_code;
  req(!code || code==codes[i],"attached descriptor mismatch");
  if(code) attached|=1u<<i;
  identity(i);
 }
 unsigned wanted=selected==0?13u:selected==1?23u:33u;
 req(attached==(native?wanted:0),"unexpected attached target set");
 req(bender_native_registry_count()==(native?6:0) && !!bender_vm.native_possible==native && bender_native_private_enabled()==priv,"publication/enable mode");
 req(!bender_vm.quantum && !bender_vm.quantum_inherit && !bender_vm.profile_table,"runtime policy changed");
 __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr)); req(!fpcr,"FPCR changed");
 printf("{\"case\":\"%s\",\"mode\":\"%s\",\"calls\":%d,\"n\":%d,\"reps\":%d,\"preflight_only\":%s,\"attribution\":%d,\"registry_count\":%d,\"private_enabled\":%d,\"attached_mask\":%u,\"fpcr\":\"%016" PRIx64 "\",\"elapsed_ns\":",argv[1],argv[2],pre?2:reps+2,n,reps,pre?"true":"false",RESIDUAL_ATTRIBUTION,bender_native_registry_count(),priv,attached,fpcr);
 if(pre || RESIDUAL_ATTRIBUTION) printf("null"); else printf("%" PRIu64,elapsed);
 printf(",\"result_bits\":\"%016" PRIx64 "\",\"checksum_bits\":\"%016" PRIx64 "\"",bits(result),bits(checksum));
#if RESIDUAL_ATTRIBUTION
 printf(",\"prepare\":%" PRIu64 ",\"args\":%" PRIu64 ",\"take\":%" PRIu64 ",\"matches\":%" PRIu64 ",\"verify\":%" PRIu64 ",\"native_continuations\":%" PRIu64 ",\"native_returns\":%" PRIu64 ",\"interp_calls\":%" PRIu64 ",\"interp_dispatches\":%" PRIu64 ",\"vm_native_exits\":%" PRIu64,hook_prepare-hp,hook_args-ha,hook_take-ht,mc,vc,bender_vm.native_continuations-bc,bender_vm.native_returns-br,bender_vm.native_interp_calls-bi,bender_vm.native_interp_dispatches-bd,bender_vm.native_vm_exits-be);
#endif
 puts("}"); bender_deinit(); return 0;
}

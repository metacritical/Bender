/* AI-authored, user-directed bounded scalar loop-tail measurement driver. */
#include "state.h"
#include "fiber.h"
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifndef TAIL_ATTRIBUTION
#error Explicit TAIL_ATTRIBUTION setting required
#endif
#ifndef BENDER_NATIVE_SCALAR_LOOP_TAIL
#error Scalar loop tail setting required
#endif
#ifndef TAIL_NATIVE_C
#error Generated native source required
#endif
static const char *names[2]={"residency-tail-linear","residency-tail-branch"}; static const int heads[2]={2,3},tails[2]={9,17}; static BenderFunction *targets[2]; static int selected;
#if TAIL_ATTRIBUTION
static uint64_t loop_hits[2],tail_hits[2];
static void loop_hook(BenderFiber*f,BenderFuncDef*d,int pc){int k;for(k=0;k<2;k++)if(targets[k]&&targets[k]->def==d)break;if(k==2||bender_fiber_frame(f)->func!=targets[k]||pc!=heads[k])exit(1);loop_hits[k]++;}
static void tail_hook(BenderFiber*f,BenderFuncDef*d,int pc){int k;for(k=0;k<2;k++)if(targets[k]&&targets[k]->def==d)break;if(k==2||bender_fiber_frame(f)->func!=targets[k]||pc!=tails[k])exit(1);tail_hits[k]++;}
#define BENDER_NATIVE_SCALAR_LOOP_HOOK(pc) loop_hook(f,d,pc)
#define BENDER_NATIVE_SCALAR_TAIL_HOOK(pc) tail_hook(f,d,pc)
#endif
#include TAIL_NATIVE_C
extern void native_init(BenderTable*);
static const BenderNativeCode* codes[2]={&nx_1_code,&nx_2_code};
static void req(int x,const char*m){if(!x){fprintf(stderr,"tail benchmark: %s\n",m);exit(1);}}
static uint64_t bits(double x){uint64_t u;memcpy(&u,&x,8);return u;}
static uint64_t clk(void){struct timespec t;req(!clock_gettime(CLOCK_MONOTONIC,&t),"clock");return (uint64_t)t.tv_sec*1000000000ULL+t.tv_nsec;}
static char*src(const char*p){FILE*f=fopen(p,"rb");req(f&&!fseek(f,0,SEEK_END),"source");long n=ftell(f);req(n>=0, "size");rewind(f);char*s=malloc(n+1);req(s&&fread(s,1,n,f)==(size_t)n,"read");fclose(f);s[n]=0;return s;}
static BenderFunction*look(BenderTable*e,const char*n){Bender v;req(bender_resolve(e,bender_csymbol(n),&v)&&bender_checktype(v,BENDER_FUNCTION),"lookup");return bender_unwrap_function(v);}
static double call(BenderFiber*f,Bender*a,uint64_t eb){Bender o;req(bender_fiber_reset(f,targets[selected],3,a)==f,"reset");req(bender_continue(f,bender_wrap_nil(),&o)==BENDER_SIGNAL_OK&&bender_checktype(o,BENDER_NUMBER),"call");double x=bender_unwrap_number(o);req(isfinite(x)&&bits(x)==eb,"bits");return x;}
static void check_identity(int k) {
    BenderFuncDef *d=targets[k]->def;
    const BenderNativeCode *c=codes[k];
    req(d->arity==3 && d->min_arity==3 && d->max_arity==3 && d->flags==c->flags &&
        d->slotcount==c->slotcount && d->bytecode_length==c->length &&
        !memcmp(d->bytecode,c->words,(size_t)c->length*sizeof(uint32_t)) &&
        bender_native_matches(d,c),"descriptor identity");
}
static void check_fpcr(void) {
    uint64_t fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    req(fpcr==0,"non-default FPCR");
}
int main(int argc,char **argv) {
    req(argc==3,"usage: tail-binary linear|branch SOURCE");
    selected=!strcmp(argv[1],"linear")?0:!strcmp(argv[1],"branch")?1:-1;
    req(selected>=0,"unknown case");
    const char *p=getenv("PREFLIGHT_ONLY");
    req(!p || !strcmp(p,"1"),"invalid preflight policy");
    const int reps=12000;
    double expected=selected?-268478.0:6250.0;
    double expected_sum=expected*reps;
    bender_init();
    req(!bender_native_registry_count() && !bender_vm.native_possible &&
        !bender_vm.profile_table && !bender_native_force_deopt,"unexpected VM policy");
    bender_vm.quantum=bender_vm.quantum_inherit=bender_vm.quantum_remaining=0;
    check_fpcr();
    BenderTable *e=bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(e));
    char *source=src(argv[2]);
    req(bender_dostring(e,source,argv[2],NULL)==BENDER_SIGNAL_OK,"source evaluation");
    free(source);
    for(int k=0;k<2;k++) {
        targets[k]=look(e,names[k]);
        bender_gcroot(bender_wrap_function(targets[k]));
        req(!targets[k]->def->native_code,"early native attachment");
        check_identity(k);
    }
    native_init(e);
    req(bender_native_registry_count()==2 && bender_vm.native_possible,"registry policy");
    Bender a[]={bender_wrap_number(64),bender_wrap_number(7),bender_wrap_number(3)};
    BenderFiber *f=bender_fiber(targets[selected],64,3,a);
    req(f!=NULL,"fiber allocation");
    bender_gcroot(bender_wrap_fiber(f));
    double result=call(f,a,bits(expected));
    result=call(f,a,bits(expected));
    uint64_t loop=0,tail=0;
#if TAIL_ATTRIBUTION
    uint64_t l0=loop_hits[selected],t0=tail_hits[selected];
#endif
    double sum=expected_sum;
    uint64_t elapsed=0;
    if(!p) {
        sum=0;
#if !TAIL_ATTRIBUTION
        uint64_t start=clk();
#endif
        for(int i=0;i<reps;i++){result=call(f,a,bits(expected));sum+=result;}
#if !TAIL_ATTRIBUTION
        elapsed=clk()-start;
#else
        loop=loop_hits[selected]-l0;
        tail=tail_hits[selected]-t0;
#endif
    }
    req(bits(sum)==bits(expected_sum),"checksum bits");
    req(targets[selected]->def->native_code==codes[selected],"selected descriptor not attached");
    req(!targets[1-selected]->def->native_code,"other descriptor unexpectedly attached");
    for(int k=0;k<2;k++) { req(look(e,names[k])==targets[k],"source binding changed"); check_identity(k); }
    check_fpcr();
    printf("{\"case\":\"%s\",\"setting\":%d,\"attribution\":%d,\"preflight_only\":%s,\"elapsed_ns\":",argv[1],BENDER_NATIVE_SCALAR_LOOP_TAIL,TAIL_ATTRIBUTION,p?"true":"false");
    if(p || TAIL_ATTRIBUTION)printf("null"); else printf("%"PRIu64,elapsed);
    printf(",\"calls\":%d,\"result_bits\":\"%016"PRIx64"\",\"checksum_bits\":\"%016"PRIx64"\",\"loop_hits\":%"PRIu64",\"tail_hits\":%"PRIu64"}\n",p?2:reps+2,bits(result),bits(sum),loop,tail);
    bender_deinit();
    return 0;
}

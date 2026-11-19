/* AI-authored bit-level guarded/boxed/local-double differential harness.
 * Poll snapshots independently verify publication BEFORE callback observation. */
#include <bender.h>
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int polls, trip, mutate, entries;
#define SLOTS 16
static Bender capture, changed;
static Bender *observed;
static Bender snapshots[64][SLOTS];
static int test_poll(int condition) {
    assert(condition); assert(polls<64);
    memcpy(snapshots[polls],observed,sizeof snapshots[0]);
    ++polls;
    if(mutate && polls==1) capture=changed;
    return trip && polls==trip;
}
#define bender_native_poll test_poll
#define BENDER_NATIVE_MANDEL_HOOK() (++entries)
#include MANDEL_GENERIC_C
#include MANDEL_GUARD_C
#include MANDEL_RESIDENT_C
#undef bender_native_poll
#define STAT_CASE(ID) case ID: out[0]=nx_##ID##_entries; out[1]=nx_##ID##_edges; out[2]=nx_##ID##_fallbacks; out[3]=nx_##ID##_ops; out[4]=nx_##ID##_vmexits; out[5]=nx_##ID##_conts; break
static void stats(int id,uint64_t out[6]) {switch(id) { STAT_CASE(801); STAT_CASE(811); STAT_CASE(821); }}
typedef struct { Bender header[BENDER_FRAME_SIZE]; Bender slots[SLOTS]; } Stack;
typedef struct { Bender slots[SLOTS],atpoll[64][SLOTS]; int result,pc,polls; uint64_t stats[6]; } Outcome;
static BenderFuncDef def;
static BenderFunction *fn;
static BenderFuncEnv env;
static Outcome execute(int arm,int pc0,Bender cr,Bender ci,Bender limit,int ordinal,int badenv,int alias,int mutation,Bender next) {
    Stack stack={0}; BenderFiber f={0}; Outcome o={0};
    static Bender constants[1];constants[0]=bender_wrap_number(-0.0);
    def.constants=constants;def.constants_length=1;
    def.bytecode=(uint32_t *)nx_801_words; def.environments_length=1;
    ((BenderStackFrame *)stack.header)->func=fn;
    for(int k=0;k<SLOTS;k++) stack.slots[k]=bender_wrap_number(k+10);
    stack.slots[0]=cr;stack.slots[1]=ci;
    capture=limit; changed=next;env.offset=0;env.length=badenv?0:1;
    env.as.values=alias>=0?stack.slots+alias:&capture;
    f.data=(Bender *)&stack;f.frame=BENDER_FRAME_SIZE;
    if(alias==-2) {env.offset=f.frame+4;env.as.fiber=&f;}
    uint32_t *pc=def.bytecode+pc0;
    observed=stack.slots; polls=0;trip=ordinal;mutate=mutation;
    uint64_t before[6];int id=801+arm*10;stats(id,before);
    o.result=arm==0?nx_801(&f,&def,&pc):arm==1?nx_811(&f,&def,&pc):nx_821(&f,&def,&pc);
    o.pc=(int)(pc-def.bytecode);o.polls=polls;
    memcpy(o.slots,stack.slots,sizeof o.slots);memcpy(o.atpoll,snapshots,sizeof o.atpoll);
    stats(id,o.stats);for(int k=0;k<6;k++)o.stats[k]-=before[k];
    return o;
}
static int values_equal(const Bender *a,const Bender *b,size_t n) {
    for(size_t k=0;k<n;k++) {
#if defined(BENDER_NANBOX_64) || defined(BENDER_NANBOX_32)
        if(memcmp(a+k,b+k,sizeof(Bender)))return 0;
#else
        /* Portable Bender struct has unspecified padding. Compare exact
         * active type/payload bits, never uninitialized C padding. */
        if(bender_type(a[k])!=bender_type(b[k]))return 0;
        if(bender_checktype(a[k],BENDER_NUMBER)) {
            double x=bender_unwrap_number(a[k]),y=bender_unwrap_number(b[k]);
            if(memcmp(&x,&y,sizeof x))return 0;
        } else if(!bender_equals(a[k],b[k]))return 0;
#endif
    }return 1;
}
static int checks;
static void pair(int pc,Bender cr,Bender ci,Bender limit,int ordinal,int badenv,int alias,int mutation,Bender next) {
    Outcome x=execute(0,pc,cr,ci,limit,ordinal,badenv,alias,mutation,next);
    for(int arm=1;arm<=2;arm++) {
        Outcome y=execute(arm,pc,cr,ci,limit,ordinal,badenv,alias,mutation,next);
        if(x.result!=y.result||x.pc!=y.pc||x.polls!=y.polls||!values_equal(x.slots,y.slots,SLOTS)||memcmp(x.stats,y.stats,sizeof x.stats)) {
            fprintf(stderr,"FAIL arm%d pc%d result%d/%d exit%d/%d polls%d/%d alias%d mutation%d\n",arm,pc,x.result,y.result,x.pc,y.pc,x.polls,y.polls,alias,mutation);
            for(int k=0;k<SLOTS;k++)if(!values_equal(x.slots+k,y.slots+k,1)) fprintf(stderr,"slot%d differs\n",k);
            abort();
        }
        checks++;
    }
}
int main(void) {
    assert(!bender_init());fn=calloc(1,sizeof(BenderFunction)+sizeof(BenderFuncEnv *));assert(fn);
    fn->def=&def;fn->envs[0]=&env;
    Bender fifty=bender_wrap_number(50),zero=bender_wrap_number(0),nil=bender_wrap_nil();
    double values[]={0,-0.0,-2,2,-1.5,0.5,nextafter(2,INFINITY),-INFINITY,INFINITY,NAN};
    for(int k=0;k<10;k++)for(int j=0;j<10;j++)for(int t=1;t<=3;t++)
        pair(0,bender_wrap_number(values[k]),bender_wrap_number(values[j]),fifty,t,0,-1,0,nil);
    pair(0,nil,zero,fifty,1,0,-1,0,nil);pair(0,zero,nil,fifty,1,0,-1,0,nil);
    Bender limits[]={nil,bender_wrap_number(-1),bender_wrap_number(-0.0),zero,bender_wrap_number(0.5),bender_wrap_number(3.5),bender_wrap_number(2147483647),bender_wrap_number(2147483648.0),bender_wrap_number(INFINITY),bender_wrap_number(NAN)};
    for(int k=0;k<10;k++) {pair(0,zero,zero,limits[k],2,0,-1,0,nil);pair(0,zero,zero,fifty,2,0,-1,1,limits[k]);}
    for(int pc=1;pc<nx_801_code.length;pc++)pair(pc,zero,zero,fifty,2,0,-1,0,nil);
    for(int slot=0;slot<SLOTS;slot++)pair(0,zero,zero,fifty,2,0,slot,0,nil);
    pair(0,zero,zero,fifty,2,0,-2,0,nil);pair(0,zero,zero,fifty,2,1,-1,0,nil);
    pair(0,zero,zero,fifty,0,0,-1,0,nil);
    for(int ordinal=1;ordinal<=50;ordinal++)pair(0,zero,zero,fifty,ordinal,0,-1,0,nil);
    assert(entries>0);
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
    for(int k=0;k<nx_801_code.length;k++) {
        assert(nx_801_retired[k]==nx_811_retired[k]);
        assert(nx_801_retired[k]==nx_821_retired[k]);
        assert(nx_801_retired_overflow[k]==nx_811_retired_overflow[k]);
        assert(nx_801_retired_overflow[k]==nx_821_retired_overflow[k]);
    }
#endif
    printf("Argument-carried/noop exact differential passed checks=%d optimized-visits=%d slots-at-return+firing-interrupt-PC+telemetry bit-exact; nonfiring poll is not an observer\n",checks,entries);
    free(fn);bender_deinit();return 0;
}

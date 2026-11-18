/* AI-authored exact-source VM/public-core/private-packet differential.
 * No benchmark, rewritten body, or inferred callee/return-type evidence. */
#include "state.h"
#include "fiber.h"
#include <bender-native-private.h>
#include <assert.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void private_hook(int,int);
#define BENDER_NATIVE_PRIVATE_PREPARE_HOOK(pc) private_hook(0,pc)
#define BENDER_NATIVE_PRIVATE_ARGS_HOOK(pc) private_hook(1,pc)
#define BENDER_NATIVE_PRIVATE_TAKE_HOOK(pc) private_hook(2,pc)
static void private_retire_hook(const BenderNativeCode *,int);
#define BENDER_NATIVE_PRIVATE_RETIRE_HOOK(owner,pc) private_retire_hook((owner),(pc))
#include NATIVE_PRIVATE_PIPELINE_C
#include NATIVE_PRIVATE_EXPLICIT_C
static void same_value(Bender a,Bender b);
static BenderFunction *functions[4], *outer_function;
static int watch_budget, budget_down, budget_up, budget_caller_down, budget_outer_up, budget_64;
static int outer_call_pc, outer_counter_slot, outer_total_slot, outer_result_slot;
void test_private_budget_hook(BenderFiber *f,uint32_t *pc,int limit) {
    if (!watch_budget) return;
    BenderFunction *fn=bender_fiber_frame(f)->func;
    if (limit==1) {
        if (fn==functions[0]) { assert(pc==fn->def->bytecode); budget_down++; }
        else if (fn==functions[3]) {
            if (pc==fn->def->bytecode) budget_caller_down++;
            else { assert(pc==fn->def->bytecode+3); budget_up++; }
        } else if (fn==outer_function) {
            assert(pc==fn->def->bytecode+outer_call_pc+1); budget_outer_up++;
        }
    } else if (limit==64 && fn==outer_function) {
        assert(pc==fn->def->bytecode+outer_call_pc+1);
        Bender *s=f->data+f->frame;
        same_value(s[outer_counter_slot],bender_wrap_number(15));
        same_value(s[outer_total_slot],bender_wrap_number(120));
        same_value(s[outer_result_slot],bender_wrap_number(8));
        budget_64++;
    }
}
static const char *names[]={"private-add","private-sub","private-mul","private-caller"};
static const BenderNativeCode *codes[]={&nx_600_code,&nx_601_code,&nx_602_code,&nx_603_code};
static const BenderNativePrivateSpec *specs[]={&nx_600_private_spec,&nx_601_private_spec,&nx_602_private_spec,&nx_603_private_spec};
static uint64_t hooks[4][4], retired[4][5];
#if defined(BENDER_NATIVE_PRIVATE_CALLS) && !BENDER_NATIVE_PRIVATE_CALLS
#define EXPECT_PRIVATE 0
#else
#define EXPECT_PRIVATE 1
#endif
static BenderAbstractType gc_observer;
static int mutation_kind, mutation_stage, mutation_mode, gc_armed, gc_seen, gc_events;
static int frame_pc(BenderFiber *f);
static void same_value(Bender a,Bender b);
static int gc_frame, gc_top, gc_start;
static uint64_t gc_prefix_base, gc_push_base, gc_call_base, gc_leaf_base;
static int gc_finalize(void *data,size_t size) {
    (void)data; (void)size;
    BenderFiber *f=bender_vm.fiber; assert(gc_armed && f);
    assert(f->frame==gc_frame && f->stacktop==gc_top && f->stackstart==gc_start);
    Bender *s=f->data+f->frame;
    /* Observe instrumentation WHILE collection runs, not merely after return.
     * CALL retires after call-enter's collection; PUSH stores/retirement must
     * already be committed when its collector can observe the pending pair. */
    if (mutation_mode) {
        if (retired[3][0]-gc_prefix_base!=1) fprintf(stderr,
            "GC retirement mismatch kind=%d stage=%d mode=%d prefix=%llu base=%llu push=%llu call=%llu leaf=%llu\n",
            mutation_kind,mutation_stage,mutation_mode,(unsigned long long)retired[3][0],
            (unsigned long long)gc_prefix_base,(unsigned long long)(retired[3][1]-gc_push_base),
            (unsigned long long)(retired[3][2]-gc_call_base),(unsigned long long)(retired[0][0]-gc_leaf_base));
        assert(retired[3][0]-gc_prefix_base==1);
        assert(retired[3][1]-gc_push_base==(uint64_t)(mutation_mode==2 && EXPECT_PRIVATE));
        assert(retired[3][2]-gc_call_base==(uint64_t)(mutation_stage==2));
#ifdef TEST_CHAIN_ONE
        assert(retired[0][0]-gc_leaf_base==0);
#else
        assert(retired[0][0]-gc_leaf_base==(uint64_t)(mutation_stage==2));
#endif
    }
    if (mutation_kind==1) f->data[f->stackstart]=bender_wrap_number(10);
    if (mutation_kind==2) s[specs[3]->arg_slot[0]]=bender_wrap_number(100);
    if (mutation_kind==3) s[0]=bender_wrap_number(10);
    if (mutation_kind==4) s[specs[3]->result_slot]=bender_wrap_number(10);
    gc_seen++; return 0;
}
static void private_boundary_gate(BenderFiber *,int,int);
void test_private_gate_hook(BenderFiber *f,int stage,int phase) {
    private_boundary_gate(f,stage,phase);
    if (!mutation_kind || stage!=mutation_stage) return;
    BenderFunction *fn=bender_fiber_frame(f)->func;
    if (fn!=(stage==1 ? functions[0] : functions[3])) return;
    if (!phase) {
        assert(!gc_armed); gc_armed=1; gc_seen=0;
        /* Store-stage observations are before corresponding collections. The
         * copied pending pair, child parameters, or returned value already
         * exist in canonical boxed storage when the collector is entered. */
        if (stage==0) {
            same_value(f->data[f->stackstart],bender_wrap_number(3));
            same_value(f->data[f->stackstart+1],bender_wrap_number(3));
        }
        if (stage==1) same_value(f->data[f->frame],bender_wrap_number(3));
        if (stage==2) same_value(f->data[f->frame+specs[3]->result_slot],bender_wrap_number(6));
        gc_frame=f->frame; gc_top=f->stacktop; gc_start=f->stackstart;
        /* Pure VM PUSH2 does not commit its local PC; generated public/private
         * cores explicitly commit original PUSH PC1 before their collection. */
        if (stage==0) assert(frame_pc(f)==(mutation_mode==0 ? 0 : 1));
        if (stage==1) assert(frame_pc(f)==0);
        if (stage==2) assert(frame_pc(f)==2);
        (void)bender_abstract(&gc_observer,1); bender_vm.next_collection=SIZE_MAX;
    } else {
        assert(gc_armed && gc_seen==1); gc_armed=0; gc_events++;
    }
}
static void private_retire_hook(const BenderNativeCode *owner,int pc) {
    int index=-1;
    for (int k=0;k<4;k++) if (codes[k]==owner ||
            (codes[k]->length==owner->length && codes[k]->arity==owner->arity &&
             codes[k]->flags==owner->flags && codes[k]->slotcount==owner->slotcount &&
             !memcmp(codes[k]->words,owner->words,(size_t)owner->length*sizeof(uint32_t)))) index=k;
    assert(index>=0 && pc>=0 && pc<(index==3 ? 5 : 2));
    retired[index][pc]++; hooks[index][3]++;
}
static void private_hook(int kind,int pc) {
    BenderFiber *f=bender_vm.fiber; assert(f);
    BenderFunction *fn=bender_fiber_frame(f)->func; int index=-1;
    for (int k=0;k<4;k++) if (functions[k]==fn) index=k;
    assert(index>=0);
    if (kind==0) assert(index==3 && pc==1);
    if (kind==1) assert(index<3 && pc==0);
    if (kind==2) assert(index==3 && pc==3);
    hooks[index][kind]++;
}
static void same_value(Bender a,Bender b) {
    assert(bender_type(a)==bender_type(b));
    if (bender_checktype(a,BENDER_NUMBER)) {
        double x=bender_unwrap_number(a),y=bender_unwrap_number(b);
        assert(!memcmp(&x,&y,sizeof x));
    } else assert(bender_equals(a,b));
}
static char *read_source(const char *path) {
    FILE *fp=fopen(path,"rb"); assert(fp); assert(!fseek(fp,0,SEEK_END));
    long n=ftell(fp); assert(n>=0); rewind(fp); char *s=malloc((size_t)n+1); assert(s);
    assert(fread(s,1,(size_t)n,fp)==(size_t)n); fclose(fp); s[n]=0; return s;
}
static BenderFunction *lookup(BenderTable *env,const char *name) {
    Bender value; assert(bender_resolve(env,bender_csymbol(name),&value));
    assert(bender_checktype(value,BENDER_FUNCTION)); return bender_unwrap_function(value);
}
static void configure(int mode) {
    bender_native_private_set_enabled(mode==2);
    for (int k=0;k<4;k++) {
        functions[k]->def->native_code=NULL;
        if (mode) assert(bender_native_register(functions[k],codes[k]));
    }
}
static int frame_pc(BenderFiber *f) {
    BenderStackFrame *fr=bender_fiber_frame(f);
    return (int)(fr->pc-fr->func->def->bytecode);
}
static void same_parked(BenderFiber *a,BenderFiber *b) {
    assert(frame_pc(a)==frame_pc(b) && a->flags==b->flags);
    assert(a->frame==b->frame && a->stackstart==b->stackstart && a->stacktop==b->stacktop);
    BenderFuncDef *d=bender_fiber_frame(a)->func->def;
    assert(d==bender_fiber_frame(b)->func->def);
    for (int s=0;s<d->slotcount;s++) same_value(a->data[a->frame+s],b->data[b->frame+s]);
}
static void differential(int leaf,Bender a,Bender b,int pc,int budget,int expect_error) {
    bender_gcroot(a); bender_gcroot(b);
    Bender args[]={bender_wrap_function(functions[leaf]),a,b};
    BenderFiber *f[3]; Bender out[3]; BenderSignal sig[3];
    for (int mode=0;mode<3;mode++) {
        f[mode]=bender_fiber(functions[3],128,3,args); assert(f[mode]);
        bender_gcroot(bender_wrap_fiber(f[mode]));
        Bender *s=f[mode]->data+f[mode]->frame;
        for (int j=3;j<functions[3]->def->slotcount;j++) s[j]=bender_wrap_number(4);
        if (pc==2) bender_fiber_push2(f[mode],bender_wrap_number(4),b);
        bender_fiber_frame(f[mode])->pc=functions[3]->def->bytecode+pc;
    }
    int done=0;
    for (int resume=0;resume<128;resume++) {
        for (int mode=0;mode<3;mode++) {
            configure(mode); int q=budget==1 && resume ? 0 : budget;
            bender_vm.quantum=q!=0; bender_vm.quantum_inherit=q;
            sig[mode]=bender_continue(f[mode],bender_wrap_nil(),out+mode);
        }
        assert(sig[0]==sig[1] && sig[1]==sig[2]);
        if (sig[0]!=BENDER_SIGNAL_INTERRUPT) {
            assert((sig[0]==BENDER_SIGNAL_ERROR)==expect_error);
            if (!expect_error) { same_value(out[0],out[1]); same_value(out[0],out[2]); }
            else { same_parked(f[0],f[1]); same_parked(f[0],f[2]); }
            done=1; break;
        }
        same_parked(f[0],f[1]); same_parked(f[0],f[2]); bender_collect();
    }
    assert(done); bender_vm.quantum=0; bender_vm.quantum_inherit=0;
    for (int mode=0;mode<3;mode++) bender_gcunroot(bender_wrap_fiber(f[mode]));
    bender_gcunroot(a); bender_gcunroot(b);
}
static void leaf_entries(void) {
    for (int leaf=0;leaf<3;leaf++) for (int entry=0;entry<2;entry++) {
        Bender outputs[3];
        for (int mode=0;mode<3;mode++) {
            configure(mode);
            Bender argv[]={bender_wrap_number(2),bender_wrap_number(3)};
            BenderFiber *f=bender_fiber(functions[leaf],128,2,argv); assert(f);
            bender_gcroot(bender_wrap_fiber(f));
            for (int s=2;s<functions[leaf]->def->slotcount;s++)
                f->data[f->frame+s]=bender_wrap_number(4);
            bender_fiber_frame(f)->pc=functions[leaf]->def->bytecode+entry;
            assert(bender_continue(f,bender_wrap_nil(),outputs+mode)==BENDER_SIGNAL_OK);
            bender_gcunroot(bender_wrap_fiber(f));
        }
        same_value(outputs[0],outputs[1]); same_value(outputs[0],outputs[2]);
    }
}
static void gc_mutation_cases(void) {
    for (int which=1;which<=4;which++) {
        mutation_kind=which; mutation_stage=which<=2 ? 0 : which==3 ? 1 : 2;
        double expected=which==2 ? 8 : which==4 ? 12 : 15;
        Bender output[3];
        int first_mode=0; /* All three modes expose the same collection seam. */
        for (int mode=first_mode;mode<3;mode++) {
            configure(mode); mutation_mode=mode;
            Bender argv[]={bender_wrap_function(functions[0]),bender_wrap_number(2),bender_wrap_number(3)};
            BenderFiber *f=bender_fiber(functions[3],128,3,argv); assert(f);
            bender_gcroot(bender_wrap_fiber(f));
            uint64_t prep=hooks[3][0],args=hooks[0][1],take=hooks[3][2];
            uint64_t prefix=retired[3][0],push=retired[3][1],call=retired[3][2];
            uint64_t arithmetic=retired[0][0],post=retired[3][3]; int old_gc=gc_events;
            gc_prefix_base=prefix; gc_push_base=push; gc_call_base=call; gc_leaf_base=arithmetic;
            assert(bender_continue(f,bender_wrap_nil(),output+mode)==BENDER_SIGNAL_OK);
            assert(!gc_armed && gc_events==old_gc+1);
            same_value(output[mode],bender_wrap_number(expected));
            if (mode==2 && EXPECT_PRIVATE) {
                assert(hooks[3][0]-prep==1);
                assert(retired[3][0]-prefix==1 && retired[3][1]-push==1);
                assert(retired[3][2]-call==1);
#ifdef TEST_CHAIN_ONE
                /* These counters describe GENERATED operations only. At each
                 * chain-one exit the VM executes the frontier op directly. */
                assert(retired[0][0]-arithmetic==0 && retired[3][3]-post==0);
#else
                assert(retired[0][0]-arithmetic==1 && retired[3][3]-post==1);
                assert(hooks[0][1]-args==(uint64_t)(which==2 || which==4));
                assert(hooks[3][2]-take==(uint64_t)(which==2));
#endif
            }
            bender_gcunroot(bender_wrap_fiber(f));
        }
        same_value(output[1],output[2]);
        if (!first_mode) same_value(output[0],output[1]);
    }
    mutation_kind=0;
}
static void control_cases(void) {
    uint64_t before=hooks[3][0];
    bender_vm.native_continuation=0;
    differential(0,bender_wrap_number(2),bender_wrap_number(3),0,0,0);
    assert(hooks[3][0]==before); bender_vm.native_continuation=1;
    bender_native_force_deopt=1;
    differential(0,bender_wrap_number(2),bender_wrap_number(3),0,0,0);
    assert(hooks[3][0]==before); bender_native_force_deopt=0;
    BenderNativeCode stale=*codes[0]; stale.flags^=1;
    assert(!bender_native_matches(functions[0]->def,&stale));
    uint32_t word=functions[0]->def->bytecode[0];
    functions[0]->def->bytecode[0]=word^UINT32_C(0x10000);
    assert(!bender_native_register(functions[0],codes[0]));
    functions[0]->def->bytecode[0]=word;
    functions[0]->def->bytecode[0]=word|128;
    assert(!bender_native_register(functions[0],codes[0]));
    functions[0]->def->bytecode[0]=word;
    assert(bender_native_register(functions[0],codes[0]));
}
static void normal_pipeline(BenderTable *env) {
    configure(0); bender_native_private_set_enabled(1); native_init(env);
    BenderFunction *run=lookup(env,"private-source-caller");
    for (int pass=0;pass<2;pass++) {
        uint64_t prep=hooks[3][0],args=hooks[0][1],take=hooks[3][2];
        BenderFiber *f=bender_fiber(run,128,0,NULL); assert(f); bender_gcroot(bender_wrap_fiber(f));
        Bender out; assert(bender_continue(f,bender_wrap_nil(),&out)==BENDER_SIGNAL_OK);
        if (pass) {
            assert((hooks[3][0]>prep)==EXPECT_PRIVATE);
#ifndef TEST_CHAIN_ONE
            assert((hooks[0][1]>args)==EXPECT_PRIVATE && (hooks[3][2]>take)==EXPECT_PRIVATE);
#endif
        }
        bender_gcunroot(bender_wrap_fiber(f));
    }
    for (int k=0;k<4;k++) assert(functions[k]->def->native_code && functions[k]->def->native_code!=codes[k]);
}
static void budget_cases(BenderTable *env) {
#ifdef TEST_CHAIN_ONE
    budget_down=budget_up=budget_caller_down=budget_outer_up=budget_64=0; watch_budget=1;
    differential(0,bender_wrap_number(2),bender_wrap_number(3),0,0,0);
    watch_budget=0;
    assert(budget_down==2 && budget_up==2 && budget_caller_down==0 && budget_outer_up==0 && budget_64==0);
#endif
    outer_function=lookup(env,"private-outer");
    BenderFuncDef *d=outer_function->def; int calls=0,incs=0;
    for (int pc=0;pc<d->bytecode_length;pc++) {
        uint32_t word=d->bytecode[pc];
        if ((word&127)==53) { calls++; outer_call_pc=pc; outer_result_slot=(word>>8)&255; }
        if ((word&127)==5 && (word>>24)==1 && ((word>>8)&255)==((word>>16)&255)) {
            incs++; outer_counter_slot=(word>>8)&255;
        }
    }
    assert(calls==1 && incs==1);
    uint32_t after=d->bytecode[outer_call_pc+1];
    assert((after&127)==6); outer_total_slot=(after>>8)&255;
    for (int mode=0;mode<3;mode++) {
        configure(mode); outer_function->def->native_code=NULL;
        if (mode) assert(bender_native_register(outer_function,&nx_604_code));
        Bender argv[]={bender_wrap_function(functions[3]),bender_wrap_function(functions[0]),
                       bender_wrap_number(2),bender_wrap_number(3),bender_wrap_number(20)};
        BenderFiber *f=bender_fiber(outer_function,128,5,argv); assert(f);
        bender_gcroot(bender_wrap_fiber(f));
        budget_down=budget_up=budget_caller_down=budget_outer_up=budget_64=0; watch_budget=mode==2;
        Bender out; assert(bender_continue(f,bender_wrap_nil(),&out)==BENDER_SIGNAL_OK);
        watch_budget=0; same_value(out,bender_wrap_number(160));
        if (mode==2 && EXPECT_PRIVATE) {
#ifdef TEST_CHAIN_ONE
            assert(budget_down==20 && budget_up==20 && budget_caller_down==20 && budget_outer_up==20);
            assert(budget_64==0); /* Four original-frame transitions per iteration. */
#else
            assert(budget_64==1);
#endif
        }
        bender_gcunroot(bender_wrap_fiber(f));
    }
    outer_function->def->native_code=NULL;
}
static void registry_cases(void) {
    static BenderNativeCode clones[65];
    static BenderNativePrivateSpec registrations[65];
    BenderNativePrivateSpec bad=*specs[0]; bad.version++;
    assert(!bender_native_private_register(&bad));
    bad=*specs[0]; bad.size--;
    assert(!bender_native_private_register(&bad));
    bad=*specs[0]; bad.code=NULL;
    assert(!bender_native_private_register(&bad));
    static BenderNativeCode invalid_codes[8];
    static BenderNativePrivateSpec invalid_specs[8];
    for (int k=0;k<8;k++) {
        invalid_codes[k]=*codes[0]; invalid_specs[k]=*specs[0]; invalid_specs[k].code=invalid_codes+k;
        if (k==0) invalid_specs[k].role=99;
        if (k==1) invalid_specs[k].ret_pc=0;
        if (k==2) invalid_specs[k].arg_slot[0]=1;
        if (k==3) invalid_specs[k].result_slot=0;
        if (k==4) invalid_specs[k].execute=NULL;
        if (k==5) invalid_codes[k].slotcount=65;
        if (k==6) invalid_codes[k].length=3;
        if (k==7) invalid_codes[k].flags|=INT32_MIN;
        assert(!bender_native_private_register(invalid_specs+k));
    }
    /* Additional objects have immutable process lifetime, including rejected
     * conflicting sidecars. Poison only one clone, never the live source route. */
    for (int k=0;k<61;k++) {
        clones[k]=*codes[0]; registrations[k]=*specs[0]; registrations[k].code=clones+k;
        assert(bender_native_private_register(registrations+k)==(k<56));
    }
    static BenderNativePrivateSpec conflict;
    conflict=registrations[0];
    assert(!bender_native_private_register(&conflict));
    assert(!bender_native_private_register(registrations));
    assert(bender_native_private_register(specs[0]));
    assert(bender_native_private_register(specs[3]));
}
static void positive(void) {
    for (int leaf=0;leaf<3;leaf++) {
        uint64_t prep=hooks[3][0],args=hooks[leaf][1],take=hooks[3][2];
        uint64_t prefix=retired[3][0],push=retired[3][1],arith=retired[leaf][0],post=retired[3][3];
        differential(leaf,bender_wrap_number(2),bender_wrap_number(3),0,0,0);
        assert((hooks[3][0]>prep)==EXPECT_PRIVATE);
        assert(retired[3][0]-prefix==2);
        assert(retired[3][1]-push==EXPECT_PRIVATE);
#ifdef TEST_CHAIN_ONE
        /* The VM, not generated C, executes arithmetic/post at these chain
         * frontiers; zero generated retirements does NOT mean no semantic op. */
        assert(retired[leaf][0]-arith==0 && retired[3][3]-post==0);
        assert(hooks[leaf][1]==args && hooks[3][2]==take);
#else
        assert(retired[leaf][0]-arith==2 && retired[3][3]-post==2);
        assert((hooks[leaf][1]>args)==EXPECT_PRIVATE);
        assert((hooks[3][2]>take)==EXPECT_PRIVATE);
#endif
    }
}
#include "native-private-call-adversaries.c"
#include "native-private-call-boundaries.c"

int main(int argc,char **argv) {
    assert(argc==2); bender_init(); bender_vm.quantum=0; bender_vm.native_continuation=1;
    BenderTable *env=bender_core_env(NULL); bender_gcroot(bender_wrap_table(env));
    char *source=read_source(argv[1]); assert(!bender_dostring(env,source,"native-private-call.ben",NULL));
    for (int k=0;k<4;k++) { functions[k]=lookup(env,names[k]); assert(bender_native_private_register(specs[k])); }
    positive(); leaf_entries();
    for (int leaf=0;leaf<3;leaf++) for (int q=0;q<=2;q++)
        differential(leaf,bender_wrap_number(2),bender_wrap_number(3),0,q,0);
    for (int pc=1;pc<5;pc++) for (int q=0;q<=2;q++)
        differential(0,bender_wrap_number(2),bender_wrap_number(3),pc,q,0);
    const double values[]={0,-0.0,0.25,-1,DBL_MAX,INFINITY,-INFINITY,NAN};
    for (int leaf=0;leaf<3;leaf++) for (size_t i=0;i<sizeof values/sizeof *values;i++)
        differential(leaf,bender_wrap_number(values[i]),bender_wrap_number(values[i]),0,0,0);
    differential(0,bender_cstringv("not numeric"),bender_wrap_number(2),0,0,1);
    differential(0,bender_wrap_number(2),bender_wrap_nil(),0,0,1);
    bender_native_private_set_enabled(0); assert(!bender_native_private_enabled());
    bender_native_private_init(); /* configuration re-read must not erase specs */
    for (int k=0;k<4;k++) assert(bender_native_private_register(specs[k]));
    control_cases();
    gc_observer.name="test/private-call-gc-observer"; gc_observer.gc=gc_finalize;
    gc_mutation_cases(); budget_cases(env); private_adversarial_cases(env); private_boundary_cases(env); normal_pipeline(env); registry_cases();
    printf("private exact-source hooks prepare=%llu args=%llu take=%llu\n",
           (unsigned long long)hooks[3][0],(unsigned long long)hooks[0][1],(unsigned long long)hooks[3][2]);
    bender_gcunroot(bender_wrap_table(env)); free(source); bender_deinit(); return 0;
}

/* AI-authored successful-write-tag differential, not a header-type assumption.
 * Existing scalar tests are included unchanged to retain their independent
 * semantic, roots, alias-overflow, original-PC retirement and debug oracles. */
#include "state.h"
#include "fiber.h"
static void write_tag_hook(BenderFiber *,BenderFuncDef *,int);
static void combined_range_hook(BenderFiber *,BenderFuncDef *,int);
#define BENDER_NATIVE_SCALAR_WRITE_TAGS_HOOK(pc) write_tag_hook(f,d,pc)
#define BENDER_NATIVE_SCALAR_RANGE_HOOK(pc) combined_range_hook(f,d,pc)
#define main existing_scalar_test_main
#include "native-scalar-loop.c"
#undef main
#include NATIVE_SCALAR_CHECKED_C
#ifndef TEST_TAGS_EMITTED
#define TEST_TAGS_EMITTED 1
#endif
#ifndef TEST_RANGE_EMITTED
#define TEST_RANGE_EMITTED 0
#endif
#if EXPECT_RAW && TEST_TAGS_EMITTED && (!defined(BENDER_NATIVE_SCALAR_WRITE_TAGS) || BENDER_NATIVE_SCALAR_WRITE_TAGS)
#define EXPECT_TAGS 1
#else
#define EXPECT_TAGS 0
#endif
#if EXPECT_RAW && TEST_RANGE_EMITTED && (!defined(BENDER_NATIVE_SCALAR_RANGE) || BENDER_NATIVE_SCALAR_RANGE)
#define EXPECT_RANGE 1
#else
#define EXPECT_RANGE 0
#endif
static const BenderNativeCode *checked[]={&nx_320_code,&nx_321_code,&nx_322_code,&nx_323_code};
static uint64_t tag_hits[4], combo_hits[4];
static void write_tag_hook(BenderFiber *f,BenderFuncDef *d,int pc) {
    int k=target_index(d); if (k<0) return;
    assert(pc==heads[k] && bender_fiber_frame(f)->func==targets[k]); tag_hits[k]++;
}
static void combined_range_hook(BenderFiber *f,BenderFuncDef *d,int pc) {
    const int sites[]={11,14,13,11};
    int k=target_index(d); if (k<0) return;
    assert(pc==sites[k] && bender_fiber_frame(f)->func==targets[k]); combo_hits[k]++;
}
static const BenderNativeCode *descriptor(int k,int mode) {
    return mode==1 ? generic[k] : mode==2 ? checked[k] : resident[k];
}
static BenderNativeStep run_descriptor(int k,int mode,BenderFiber *f,int budget) {
    uint32_t *pc=bender_fiber_frame(f)->pc;
    bender_vm.quantum=budget!=0; bender_vm.quantum_remaining=budget;
    BenderNativeStep r=descriptor(k,mode)->execute(f,targets[k]->def,&pc);
    bender_fiber_frame(f)->pc=pc; bender_vm.quantum=0; return r;
}
static void triple(int k,int pc,Bender *s,int budget) {
    BenderFiber *f[3]; BenderNativeStep result[3];
    for (int m=0;m<3;m++) f[m]=spawn(k,pc,s);
    for (int m=0;m<3;m++) result[m]=run_descriptor(k,m+1,f[m],budget);
    assert(result[0]==result[1] && result[1]==result[2]);
    same_state(k,f[0],f[1]); same_state(k,f[0],f[2]); bender_collect();
    same_state(k,f[0],f[1]); same_state(k,f[0],f[2]);
    for (int m=0;m<3;m++) release(f[m]);
}
static void four_vm(int k,int pc,Bender *s,int budget) {
    BenderFiber *f[4]; BenderSignal sig[4]; Bender out[4]; int done=0;
    for (int m=0;m<4;m++) f[m]=spawn(k,pc,s);
    for (int resume=0;resume<128;resume++) {
        for (int m=0;m<4;m++) {
            targets[k]->def->native_code=NULL;
            if (m) assert(bender_native_register(targets[k],descriptor(k,m)));
            int q=budget==1 && resume ? 0 : budget;
            bender_vm.quantum=q!=0; bender_vm.quantum_inherit=q;
            sig[m]=bender_continue(f[m],bender_wrap_nil(),out+m);
        }
        for (int m=1;m<4;m++) { assert(sig[0]==sig[m]); same_value(out[0],out[m]); }
        if (sig[0]!=BENDER_SIGNAL_INTERRUPT) { assert(sig[0]==BENDER_SIGNAL_OK); done=1; break; }
        assert(pc_of(f[0])==latches[k]);
        for (int m=1;m<4;m++) same_state(k,f[0],f[m]);
        bender_collect();
    }
    assert(done); bender_vm.quantum=0; bender_vm.quantum_inherit=0;
    for (int m=0;m<4;m++) release(f[m]);
}
static void all_pc_cases(void) {
    Bender s[16];
    for (int k=0;k<4;k++) {
        identity(targets[k],checked[k]);
        for (int pc=0;pc<resident[k]->length;pc++) {
            seed(k,s,6,0.25); s[counters[k]]=bender_wrap_number(1);
            for (int budget=0;budget<=2;budget++) triple(k,pc,s,budget);
            four_vm(k,pc,s,0);
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
            four_vm(k,pc,s,1); four_vm(k,pc,s,2);
#endif
        }
        targets[k]->def->native_code=NULL;
    }
}
static Bender heap_marker(int value) {
    Bender root=bender_wrap_table(bender_table(1)); bender_gcroot(root);
    bender_table_put(bender_unwrap_table(root),bender_ckeywordv("alive"),bender_wrap_integer(value));
    return root;
}
static void conditional_root_cases(void) {
    Bender s[16];
    for (int nonwrite=0;nonwrite<2;nonwrite++) {
        seed(3,s,nonwrite ? 5 : 0,0.25);
        s[4]=bender_wrap_number(nonwrite ? 3 : 0);
        Bender root=heap_marker(91); s[3]=root;
        uint64_t before=tag_hits[3];
        triple(3,3,s,0);
        assert((tag_hits[3]>before)==EXPECT_TAGS);
        four_vm(3,3,s,0); bender_gcunroot(root);
    }
    /* i=2 writes carry=.5, i=3 skips that write. A later-iteration flush MUST
     * retain the previous numeric value even though this arm did not write. */
    seed(3,s,5,0.25); s[4]=bender_wrap_number(2);
    Bender root=heap_marker(92); s[3]=root;
    BenderFiber *f[3];
    for (int m=0;m<3;m++) f[m]=spawn(3,3,s);
    bender_gcunroot(root);
    for (int m=0;m<3;m++) {
        BenderNativeStep step=run_descriptor(3,m+1,f[m],2);
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
        assert(step==BENDER_NATIVE_INTERRUPT && pc_of(f[m])==12);
        same_value(slots(f[m])[4],bender_wrap_number(4));
#else
        /* Without polling, execution crosses the original loop exit and its
         * generic postlude, stopping at the actual source RET PC16. */
        assert(resident[3]->length==17);
        assert(step==BENDER_NATIVE_VM && pc_of(f[m])==16);
#endif
        same_value(slots(f[m])[3],bender_wrap_number(0.5));
    }
    same_state(3,f[0],f[1]); same_state(3,f[0],f[2]); bender_collect();
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
    /* External parked mutation must survive the next invocation's skip arm:
     * successful-write tags never justify treating clean incoming carry as N. */
    root=heap_marker(93);
    for (int m=0;m<3;m++) slots(f[m])[3]=root;
    bender_gcunroot(root); bender_collect();
    for (int m=0;m<3;m++) {
        assert(run_descriptor(3,m+1,f[m],0)==BENDER_NATIVE_VM);
        same_value(slots(f[m])[3],root);
        assert(bender_unwrap_integer(bender_table_get(bender_unwrap_table(slots(f[m])[3]),
               bender_ckeywordv("alive")))==93);
    }
    same_state(3,f[0],f[1]); same_state(3,f[0],f[2]); bender_collect();
#endif
    for (int m=0;m<3;m++) release(f[m]);
}
/* Supplemental-only successful NIL writes, with incoming arbitrary roots. */
static void singleton_nil_unit(void) {
    const BenderNativeCode *codes[]={&nx_319_code,&nx_329_code,&nx_309_code};
    const BenderNativeCode *r=codes[2];
    BenderFuncDef *d=bender_funcdef_alloc();
    d->flags=r->flags; d->arity=d->min_arity=d->max_arity=2; d->slotcount=r->slotcount;
    d->bytecode_length=r->length;
    d->bytecode=bender_malloc((size_t)r->length*sizeof(uint32_t));
    memcpy(d->bytecode,r->words,(size_t)r->length*sizeof(uint32_t));
    BenderFunction *fn=bender_thunk(d); bender_gcroot(bender_wrap_function(fn));
    for (int trips=0;trips<=3;trips+=3) for (int budget=0;budget<=2;budget++) {
        Bender root=heap_marker(94), s[16];
        for (int j=0;j<16;j++) s[j]=bender_wrap_number(0);
        s[0]=bender_wrap_number(trips); s[6]=root; s[7]=root;
        BenderFiber *f[3]; BenderNativeStep result[3]; int pc[3];
        for (int m=0;m<3;m++) {
            f[m]=bender_fiber(fn,64,2,s); assert(f[m]); bender_gcroot(bender_wrap_fiber(f[m]));
            memcpy(slots(f[m]),s,(size_t)d->slotcount*sizeof(Bender));
        }
        bender_gcunroot(root);
        for (int m=0;m<3;m++) {
            uint32_t *p=d->bytecode;
            bender_vm.quantum=budget!=0; bender_vm.quantum_remaining=budget;
            result[m]=codes[m]->execute(f[m],d,&p); pc[m]=(int)(p-d->bytecode);
        }
        bender_vm.quantum=0;
        assert(result[0]==result[1] && result[1]==result[2]);
        assert(pc[0]==pc[1] && pc[1]==pc[2]);
        assert(f[0]->flags==f[1]->flags && f[1]->flags==f[2]->flags);
        for (int j=0;j<d->slotcount;j++) {
            same_value(slots(f[0])[j],slots(f[1])[j]);
            same_value(slots(f[0])[j],slots(f[2])[j]);
        }
        bender_collect();
        for (int m=0;m<3;m++) {
            same_value(slots(f[m])[6],trips ? bender_wrap_nil() : root);
            same_value(slots(f[m])[7],trips ? bender_wrap_nil() : root);
            if (!trips) assert(bender_unwrap_integer(bender_table_get(
                bender_unwrap_table(slots(f[m])[6]),bender_ckeywordv("alive")))==94);
            release(f[m]);
        }
    }
    bender_gcunroot(bender_wrap_function(fn));
}
int main(int argc,char **argv) {
    assert(argc==2); char *source=read_source(argv[1]); bender_init();
    bender_vm.quantum=0; BenderTable *env=load(source);
    assert(bender_native_registry_count()==0);
    source_cases(); supplemental_copies(); raw_units();
    all_pc_cases(); conditional_root_cases(); singleton_nil_unit();
    uint64_t before[4], range_before[4];
    for (int k=0;k<4;k++) { before[k]=tag_hits[k]; range_before[k]=combo_hits[k]; }
    normal_pipeline(source);
    for (int k=0;k<4;k++) {
        assert((tag_hits[k]>before[k])==EXPECT_TAGS);
        assert((combo_hits[k]>range_before[k])==EXPECT_RANGE);
        printf("write-tags NORMAL exact source %s selected=%llu range-combo=%llu\n",names[k],
               (unsigned long long)(tag_hits[k]-before[k]),
               (unsigned long long)(combo_hits[k]-range_before[k]));
    }
    bender_gcunroot(bender_wrap_table(env)); free(source); bender_deinit();
    puts("write-tags/current-scalar/generic/VM exact-state correctness passed"); return 0;
}

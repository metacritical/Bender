/* AI-authored independent range-vs-current-scalar-vs-generic/VM differential.
 * Reuse existing semantic oracles unchanged; no production sources are included
 * beyond generated descriptors and the runtime's normal public/internal headers.
 * No timing, throughput claim, or compiler-optimized source reconstruction. */
#include "state.h"
#include "fiber.h"
#include <fenv.h>
static void range_source_hook(BenderFiber *, BenderFuncDef *, int);
#define BENDER_NATIVE_SCALAR_RANGE_HOOK(pc) range_source_hook(f,d,pc)
#define main existing_scalar_test_main
#include "native-scalar-loop.c"
#undef main
#include NATIVE_SCALAR_CHECKED_C

#ifndef TEST_RANGE_EMITTED
#define TEST_RANGE_EMITTED 1
#endif
#if EXPECT_RAW && TEST_RANGE_EMITTED && (!defined(BENDER_NATIVE_SCALAR_RANGE) || BENDER_NATIVE_SCALAR_RANGE)
#define EXPECT_RANGE 1
#else
#define EXPECT_RANGE 0
#endif
static const BenderNativeCode *checked[] = {&nx_320_code,&nx_321_code,&nx_322_code,&nx_323_code};
static const int sites[] = {11,14,13,11};
static uint64_t range_hits[4];
static void range_source_hook(BenderFiber *f, BenderFuncDef *d, int pc) {
    int k = target_index(d);
    if (k < 0) return; /* Assembler witness never counts as source activation. */
    assert(pc == sites[k] && bender_fiber_frame(f)->func == targets[k]);
    double i = bender_unwrap_number(slots(f)[counters[k]]);
    double n = bender_unwrap_number(slots(f)[0]);
    assert(isfinite(i) && isfinite(n));
    assert(i >= 0 && i <= 2147483647.0 && n >= 0 && n <= 2147483646.0);
    range_hits[k]++;
}
static const BenderNativeCode *descriptor(int k, int mode) {
    return mode == 1 ? generic[k] : mode == 2 ? checked[k] : resident[k];
}
static BenderNativeStep run_descriptor(int k, int mode, BenderFiber *f, int budget) {
    uint32_t *pc = bender_fiber_frame(f)->pc;
    bender_vm.quantum = budget != 0; bender_vm.quantum_remaining = budget;
    BenderNativeStep result = descriptor(k,mode)->execute(f,targets[k]->def,&pc);
    bender_fiber_frame(f)->pc = pc; bender_vm.quantum = 0; return result;
}
static void triple(int k, int pc, Bender *s, int budget) {
    BenderFiber *f[3]; BenderNativeStep result[3];
    for (int m=0;m<3;m++) f[m]=spawn(k,pc,s);
    for (int m=0;m<3;m++) result[m]=run_descriptor(k,m+1,f[m],budget);
    assert(result[0]==result[1] && result[1]==result[2]);
    same_state(k,f[0],f[1]); same_state(k,f[0],f[2]);
    bender_collect(); same_state(k,f[0],f[1]); same_state(k,f[0],f[2]);
    for (int m=0;m<3;m++) release(f[m]);
}
static void attach_four(int k, int mode) {
    targets[k]->def->native_code=NULL;
    if (mode) assert(bender_native_register(targets[k],descriptor(k,mode)));
}
/* Four tiers use the SAME FuncDef, never replay a copied source function. */
static void four_vm(int k, int pc, Bender *s, int budget, int mutate) {
    BenderFiber *f[4]; Bender out[4]; BenderSignal sig[4]; int done=0;
    for (int m=0;m<4;m++) f[m]=spawn(k,pc,s);
    for (int resume=0;resume<128;resume++) {
        for (int m=0;m<4;m++) {
            attach_four(k,m);
            int q=budget==1 && resume ? 0 : budget;
            bender_vm.quantum=q!=0; bender_vm.quantum_inherit=q;
            sig[m]=bender_continue(f[m],bender_wrap_nil(),out+m);
        }
        for (int m=1;m<4;m++) { assert(sig[0]==sig[m]); same_value(out[0],out[m]); }
        if (sig[0]!=BENDER_SIGNAL_INTERRUPT) { assert(sig[0]==BENDER_SIGNAL_OK); done=1; break; }
        assert(pc_of(f[0])==latches[k]);
        for (int m=1;m<4;m++) same_state(k,f[0],f[m]);
        if (mutate && !resume) {
            uint64_t old=range_hits[k], scalar_old=hits[k];
            for (int m=0;m<4;m++) {
                /* Resume starts at the unretired latch, then reaches header.
                 * Negative finite i must select checked scalar, not stale FAST. */
                slots(f[m])[counters[k]]=bender_wrap_number(-1);
                slots(f[m])[0]=bender_wrap_number(0);
            }
            bender_collect();
            for (int m=0;m<4;m++) {
                attach_four(k,m); bender_vm.quantum=0; bender_vm.quantum_inherit=0;
                sig[m]=bender_continue(f[m],bender_wrap_nil(),out+m);
            }
            for (int m=1;m<4;m++) { assert(sig[0]==sig[m]); same_value(out[0],out[m]); }
            assert(sig[0]==BENDER_SIGNAL_OK);
            assert(range_hits[k]==old); /* Recheck invocation/carried entry. */
            assert((hits[k]>scalar_old)==EXPECT_RAW);
            done=1; break;
        }
        bender_collect();
    }
    assert(done); bender_vm.quantum=0; bender_vm.quantum_inherit=0;
    for (int m=0;m<4;m++) release(f[m]);
}
static void guard_case(int k, double n, double i, int fast, int raw) {
    Bender s[16]; seed(k,s,n,0.25); s[counters[k]]=bender_wrap_number(i);
    uint64_t before=range_hits[k], scalar_before=hits[k];
    BenderFiber *f=spawn(k,heads[k],s);
    assert(run_descriptor(k,3,f,0)==BENDER_NATIVE_VM);
    assert((range_hits[k]>before)==(EXPECT_RANGE && fast));
    assert((hits[k]>scalar_before)==(EXPECT_RAW && raw));
    release(f); triple(k,heads[k],s,0); four_vm(k,heads[k],s,0,0);
}
static void range_cases(void) {
    Bender s[16];
    for (int k=0;k<4;k++) {
        identity(targets[k],checked[k]);
        for (int pc=0;pc<resident[k]->length;pc++) {
            seed(k,s,6,0.25); s[counters[k]]=bender_wrap_number(1);
            for (int budget=0;budget<=2;budget++) triple(k,pc,s,budget);
            four_vm(k,pc,s,0,0);
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
            four_vm(k,pc,s,1,0); four_vm(k,pc,s,2,0);
#endif
        }
        guard_case(k,0,0,1,1); guard_case(k,-0.0,-0.0,1,1);
        guard_case(k,0.75,0.25,1,1); guard_case(k,3.25,0.5,1,1);
        guard_case(k,2147483646.0,2147483645.5,1,1);
        guard_case(k,2147483646.0,nextafter(2147483646.0,INFINITY),1,1);
        guard_case(k,2147483646.0,2147483647.0,1,1); /* Valid zero-trip proof entry. */
        guard_case(k,0,-1,0,1); guard_case(k,-1,0,0,1);
        guard_case(k,2147483646.0,nextafter(2147483647.0,INFINITY),0,1);
        guard_case(k,2147483647.0,2147483647.0,0,1);
        guard_case(k,DBL_MAX,DBL_MAX,0,1); /* Huge bound never causes huge test loop. */
        guard_case(k,0,DBL_MAX,0,1); guard_case(k,-INFINITY,0,0,0);
        guard_case(k,INFINITY,INFINITY,0,0); guard_case(k,NAN,NAN,0,0);
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
        seed(k,s,8,0.25); four_vm(k,0,s,1,1); four_vm(k,0,s,2,1);
#endif
        /* The finite-result proof must not remove overflow checks elsewhere. */
        seed(k,s,2,DBL_MAX); s[accumulators[k]]=bender_wrap_number(DBL_MAX);
        s[counters[k]]=bender_wrap_number(1); triple(k,heads[k],s,0);
        four_vm(k,heads[k],s,0,0);
        printf("range source %s proof-entry=%llu checked-fallback-and-all-PC-state-covered\n",
               names[k],(unsigned long long)range_hits[k]);
        assert((range_hits[k]>0)==EXPECT_RANGE);
        targets[k]->def->native_code=NULL;
    }
}
static void nonnumeric_guards(void) {
    Bender s[16];
    for (int k=0;k<4;k++) {
        for (int which=0;which<2;which++) {
            for (int tag=0;tag<4;tag++) {
                seed(k,s,0,0.25);
                Bender value=tag==0 ? bender_wrap_nil() : tag==1 ? bender_wrap_false() :
                    tag==2 ? bender_cstringv("not a numeric guard") : bender_wrap_table(bender_table(0));
                bender_gcroot(value);
                s[which ? counters[k] : 0]=value;
                uint64_t before=range_hits[k], scalar_before=hits[k];
                for (int budget=0;budget<=2;budget++) triple(k,heads[k],s,budget);
                assert(range_hits[k]==before && hits[k]==scalar_before);
                bender_gcunroot(value);
            }
        }
    }
}
static void rounding_cases(void) {
    int original=fegetround();
    const int modes[]={FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO};
    for (size_t m=0;m<sizeof modes/sizeof *modes;m++) {
        assert(!fesetround(modes[m]));
        guard_case(0,0.75,0.25,1,1);
        /* Exact real sum 1+2^-53 is a binary64 midpoint. This distinguishes
         * directed rounding from nearest/ties-to-even, rather than comparing
         * four modes on additions that happen to be exact in every mode. */
        guard_case(0,0.75,0x1p-53,1,1);
        Bender s[16]; seed(0,s,0.75,0.25);
        s[counters[0]]=bender_wrap_number(0x1p-53);
        BenderFiber *f=spawn(0,heads[0],s);
        assert(run_descriptor(0,3,f,0)==BENDER_NATIVE_VM);
        double expected=modes[m]==FE_UPWARD ? nextafter(1.0,INFINITY) : 1.0;
        same_value(slots(f)[counters[0]],bender_wrap_number(expected));
        release(f);
        guard_case(0,2147483646.0,nextafter(2147483646.0,-INFINITY),1,1);
    }
    assert(!fesetround(original));
}
int main(int argc,char **argv) {
    assert(argc==2); char *source=read_source(argv[1]); bender_init();
    bender_vm.quantum=0; BenderTable *env=load(source);
    assert(bender_native_registry_count()==0);
    /* Existing unchanged oracles include heap roots, complete retirement traces,
     * alias arithmetic overflow, original-PC interrupts and raw/debug identity. */
    source_cases(); supplemental_copies(); raw_units();
    range_cases(); nonnumeric_guards(); rounding_cases();
    uint64_t before[4]; for (int k=0;k<4;k++) before[k]=range_hits[k];
    normal_pipeline(source);
    for (int k=0;k<4;k++) assert((range_hits[k]>before[k])==EXPECT_RANGE);
    bender_gcunroot(bender_wrap_table(env)); free(source); bender_deinit();
    puts("range/current-scalar/generic/VM exact-source correctness passed"); return 0;
}

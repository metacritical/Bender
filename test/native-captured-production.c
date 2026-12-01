/* AI-authored compiled executor/VM differential and exact deopt seams. */
#include "state.h"
#include "fiber.h"
#include "gc.h"
#include <assert.h>
#include <fenv.h>
#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
static int captured_test_pc = -1, captured_test_after;
#define CAPTURED_TEST_BUILD 1
#include NATIVE_EXECUTOR_C
#if BENDER_NATIVE_TELEMETRY
#define STAT_ASSERT(x) assert(x)
#else
#define STAT_ASSERT(x) ((void)0)
#endif
static uint64_t bits(Bender b) { double x = bender_unwrap_number(b); uint64_t u; memcpy(&u, &x, 8); return u; }
static double from_bits(uint64_t u) { double x; memcpy(&x,&u,8); return x; }
static uint64_t rng = UINT64_C(0x83fb392fae1527d1);
static uint64_t next_random(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return rng; }
static BenderFunction *closure(BenderTable *e) {
    Bender out;
    const char *s = "(do (def LINE-LEN 60) (def IM 139968) (def IA 3877) (def IC 29573) (var seed 42) (defn gen-random [] (set seed (% (+ (* seed IA) IC) IM)) (/ (* 1.0 seed) IM)) gen-random)";
    assert(!bender_dostring(e, s, "captured-fixture", &out));
    assert(bender_checktype(out, BENDER_FUNCTION)); bender_gcroot(out);
    return bender_unwrap_function(out);
}
static Bender call(BenderFunction *f) {
    Bender result; assert(bender_pcall(f, 0, NULL, &result, NULL) == BENDER_SIGNAL_OK); return result;
}
static void initcells(BenderFuncEnv *env, double m, double a, double c, double seed) {
    assert(!env->offset && env->length > 4 && env->as.values);
    env->as.values[1] = bender_wrap_number(m); env->as.values[2] = bender_wrap_number(a);
    env->as.values[3] = bender_wrap_number(c); env->as.values[4] = bender_wrap_number(seed);
}
int main(void) {
    assert(!bender_init()); BenderTable *e = bender_core_env(NULL); bender_gcroot(bender_wrap_table(e));
    BenderFunction *vm = closure(e), *native = closure(e);
    /* Compile and root fresh definitions before repeated pcall GC pressure. */
    BenderFunction *lazy = closure(e), *ambiguous = closure(e);
    Bender hooks; assert(!bender_dostring(e, "(do (def effects @[]) (def hook @{:* (fn [x y] (array/push effects :mul) 123) :r* (fn [x y] (array/push effects :rmul) 123) :r+ (fn [x y] (array/push effects :radd) 123) :r% (fn [x y] (array/push effects :rrem) 123) :r/ (fn [x y] (array/push effects :rdiv) 123)}) [hook effects])", "captured-overload", &hooks));
    bender_gcroot(hooks); const Bender *hook_items=bender_unwrap_tuple(hooks);
    Bender hook=hook_items[0]; BenderArray *effects=bender_unwrap_array(hook_items[1]);
    assert(bender_native_matches(native->def, &nx_1_code));
    assert(bender_native_register(native, &nx_1_code));
    BenderFuncEnv *a = vm->envs[0], *b = native->envs[0];
    assert(a != b);
    /* One compiled factory creates two different environments on one FuncDef. */
    Bender factory_value; const char *factory_source = "(fn [] (def LINE-LEN 60) (def IM 139968) (def IA 3877) (def IC 29573) (var seed 42) (fn gen-random [] (set seed (% (+ (* seed IA) IC) IM)) (/ (* 1.0 seed) IM)))";
    assert(!bender_dostring(e, factory_source, "captured-factory", &factory_value));
    bender_gcroot(factory_value); BenderFunction *factory = bender_unwrap_function(factory_value);
    Bender x1 = call(factory); bender_gcroot(x1);
    Bender x2 = call(factory); bender_gcroot(x2);
    BenderFunction *f1 = bender_unwrap_function(x1), *f2 = bender_unwrap_function(x2);
    assert(f1->def == f2->def && f1->envs[0] != f2->envs[0]);
    assert(bender_native_register(f1, &nx_1_code));
    initcells(f1->envs[0],139968,3877,29573,42);
    initcells(f2->envs[0],139968,3877,29573,7);
    (void)call(f1); (void)call(f2); (void)call(f1);
    assert(bender_unwrap_number(f1->envs[0]->as.values[4]) == 102040);
    assert(bender_unwrap_number(f2->envs[0]->as.values[4]) == 56712);
    /* Two GC-managed closure objects may also share the same captured env. */
    BenderFunction *shared = bender_gcalloc(BENDER_MEMORY_FUNCTION, sizeof(*shared) + sizeof(BenderFuncEnv *));
    shared->def = f1->def; shared->envs[0] = f1->envs[0]; bender_gcroot(bender_wrap_function(shared));
    initcells(f1->envs[0],139968,3877,29573,42);
    (void)call(f1); (void)call(shared);
    assert(bender_unwrap_number(f1->envs[0]->as.values[4]) == 102040);
    nx_1_commits = nx_1_entries = 0;
    for (int i = 0; i < 10000; i++) {
        double m = 1.0 + (double)(next_random() % 1000000000) / 19.0;
        double x = (double)(int32_t)next_random() / 17.0;
        double y = (double)(int32_t)next_random() / 31.0;
        double z = (double)(int32_t)next_random() / 13.0;
        if (!(i % 101)) z = -0.0;
        if (!(i % 103)) x = 0x1p-1074;
        if (!(i % 107)) y = -0x1p-1074;
        initcells(a,m,x,y,z); initcells(b,m,x,y,z);
        Bender expected = call(vm), actual = call(native);
        assert(bits(expected) == bits(actual)); assert(bits(a->as.values[4]) == bits(b->as.values[4]));
    }
    STAT_ASSERT(nx_1_commits == 10000 && nx_1_entries == 10000);
    /* Compare observable doubles under each supported fenv rounding mode. */
    int initial_round=fegetround();
    const int rounding[] = {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO};
    for (unsigned r=0;r<sizeof rounding/sizeof *rounding;r++) {
        assert(!fesetround(rounding[r]));
        for (int i=0;i<100;i++) {
            double m=1.0+(double)(next_random()%100000)/7.0;
            double x=(double)(int32_t)next_random()/17.0;
            double y=(double)(int32_t)next_random()/31.0;
            double z=(double)(int32_t)next_random()/13.0;
            initcells(a,m,x,y,z); initcells(b,m,x,y,z);
            Bender va=call(vm), vb=call(native);
            assert(bits(va)==bits(vb) && bits(a->as.values[4])==bits(b->as.values[4]));
        }
    }
    assert(!fesetround(initial_round));
    /* In-domain IEEE patterns with random signs, exponents and mantissas.
     * Construct the divisor positive with exponent 1023..1354 (<= 1e100). */
    for (int i=0;i<3000;i++) {
        double values[4];
        for (int j=0;j<4;j++) {
            uint64_t u=next_random(), exp=next_random() % 1355;
            if (j==0) exp=1023+(next_random()%330);
            u=(u & UINT64_C(0x800fffffffffffff)) | (exp << 52);
            if (j==0) u &= UINT64_C(0x7fffffffffffffff);
            values[j]=from_bits(u);
        }
        initcells(a,values[0],values[1],values[2],values[3]);
        initcells(b,values[0],values[1],values[2],values[3]);
        uint64_t prior=nx_1_commits; Bender va=call(vm), vb=call(native);
        STAT_ASSERT(nx_1_commits==prior+1); (void)prior;
        assert(bits(va)==bits(vb) && bits(a->as.values[4])==bits(b->as.values[4]));
    }
    /* Raw IEEE bit patterns, including exceptional and outside-domain inputs:
     * fallback executes the interpreter in its original order. */
    const uint64_t patterns[] = {0, UINT64_C(0x8000000000000000), 1,
        UINT64_C(0x8000000000000001), UINT64_C(0x0010000000000000),
        UINT64_C(0x3ff0000000000000), UINT64_C(0xbff0000000000000),
        UINT64_C(0x7fefffffffffffff), UINT64_C(0x7ff0000000000000),
        UINT64_C(0xfff0000000000000), UINT64_C(0x7ff8000000000001)};
    for (int slot=1;slot<=4;slot++) for (unsigned i=0;i<sizeof patterns/sizeof *patterns;i++) {
        initcells(a,139968,3877,29573,42); initcells(b,139968,3877,29573,42);
        Bender v=bender_wrap_number(from_bits(patterns[i]));
        a->as.values[slot]=v; b->as.values[slot]=v;
        Bender va=call(vm), vb=call(native);
        assert(bits(va)==bits(vb) && bits(a->as.values[4])==bits(b->as.values[4]));
    }
    /* Reproducible arbitrary raw bit patterns, including arbitrary NaN payloads,
     * across all inputs. Inadmissible patterns exercise unchanged fallback. */
    for (int i=0;i<3000;i++) {
        initcells(a,139968,3877,29573,42); initcells(b,139968,3877,29573,42);
        for (int slot=1;slot<=4;slot++) {
            Bender v=bender_wrap_number(from_bits(next_random()));
            /* NaN-boxed payloads may encode a pointer/type, not a number. */
            if (!bender_checktype(v,BENDER_NUMBER)) v=bender_wrap_number(NAN);
            a->as.values[slot]=v; b->as.values[slot]=v;
        }
        Bender va=call(vm), vb=call(native);
        assert(bits(va)==bits(vb) && bits(a->as.values[4])==bits(b->as.values[4]));
    }
    /* Each captured operand invokes its VM method in the same order and
     * count; numeric native guard must fall back before any side effect. */
    for (int slot=1;slot<=4;slot++) {
        initcells(a,139968,3877,29573,42); initcells(b,139968,3877,29573,42);
        a->as.values[slot]=hook; b->as.values[slot]=hook; effects->count=0;
        uint64_t commit_before=nx_1_commits, type_before=nx_1_guards[3];
        Bender overloaded_vm=call(vm); int count=effects->count; assert(count>0 && count<=4);
        Bender expected_effects[4]; memcpy(expected_effects,effects->data,(size_t)count*sizeof(Bender)); effects->count=0;
        Bender overloaded_native=call(native); assert(effects->count==count);
        for (int i=0;i<count;i++) assert(bender_equals(expected_effects[i],effects->data[i]));
        assert(bits(overloaded_vm)==bits(overloaded_native));
        assert(bits(a->as.values[4])==bits(b->as.values[4]));
        STAT_ASSERT(nx_1_commits==commit_before && nx_1_guards[3]==type_before+1);
        (void)commit_before; (void)type_before;
    }
    /* Lazy attachment and duplicate-descriptor ambiguity. */
    assert(lazy->def != native->def);
    bender_native_registry_add(&nx_1_code);
    initcells(lazy->envs[0],139968,3877,29573,42);
    uint64_t before = nx_1_commits;
    /* C1: discovery occurs at run_vm entry, so execution starts at PC0 of
     * the same call (formerly the per-dispatch probe at PC0 ran it next call). */
    (void)call(lazy);
    assert(lazy->def->native_code == &nx_1_code); STAT_ASSERT(nx_1_commits == before + 1);
    (void)call(lazy); STAT_ASSERT(nx_1_commits == before + 2);
    BenderNativeCode duplicate = nx_1_code;
    bender_native_registry_add(&duplicate);
    (void)call(ambiguous);
    assert(!ambiguous->def->native_code);
    /* Invalidation must reject changed words before the executor is entered. */
    uint32_t original = native->def->bytecode[0];
    native->def->bytecode[0] ^= 256; bender_native_invalidate();
    assert(!bender_native_revalidate(native->def));
    native->def->bytecode[0] = original; bender_native_invalidate();
    assert(bender_native_revalidate(native->def));
    /* AI-authored: captured writes require the live environment proof on
     * every epoch even if the descriptor, words and env count still match. */
    assert(native->def->environments[0] == -1);
    native->def->environments[0] = 0; bender_native_invalidate();
    assert(!bender_native_revalidate(native->def));
    native->def->environments[0] = -1; bender_native_invalidate();
    assert(bender_native_revalidate(native->def));
    /* Exact pure exits: observe the original boxed slots and seed at every seam. */
    Bender raw[BENDER_FRAME_SIZE + 4]; BenderFiber f; memset(&f,0,sizeof f);
    f.data=raw; f.frame=BENDER_FRAME_SIZE; f.capacity=BENDER_FRAME_SIZE+4;
    for (int k=0; k<13; k++) for (int after=0; after<2; after++) {
        memset(raw,0,sizeof raw); BenderStackFrame *fr=(BenderStackFrame *)raw; fr->func=native;
        for (int j=0; j<4; j++) raw[BENDER_FRAME_SIZE+j]=bender_wrap_number(90+j);
        initcells(b,139968,3877,29573,42); uint32_t *pc=native->def->bytecode;
        captured_test_pc=k; captured_test_after=after; uint64_t commits=nx_1_commits;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
        uint64_t retired_before[14]; memcpy(retired_before,nx_1_retired,sizeof retired_before);
#endif
        assert(nx_1(&f,native->def,&pc)==BENDER_NATIVE_VM);
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
        for (int j=0;j<14;j++) assert(nx_1_retired[j]-retired_before[j] == (uint64_t)(j < k+after));
#endif
        assert(pc==native->def->bytecode+k+after);
        STAT_ASSERT(nx_1_commits-commits == (uint64_t)(k>7 || (k==7 && after))); (void)commits;
        int retired = k + after;
        Bender *s = raw + BENDER_FRAME_SIZE;
        /* Exact step model, including untouched sentinel slots. */
        double want0 = retired >= 11 ? 52439 : retired >= 5 ? 192407 : retired >= 1 ? 42 : 90;
        double want1 = retired >= 13 ? 52439.0/139968.0 : retired >= 9 ? 1 : retired >= 6 ? 139968 : retired >= 4 ? 29573 : retired >= 2 ? 3877 : 91;
        double want2 = retired >= 7 ? 52439 : retired >= 3 ? 162834 : 92;
        double want3 = retired >= 12 ? 139968 : retired >= 10 ? 52439 : 93;
        double wants[] = {want0, want1, want2, want3};
        for (int j=0; j<4; j++) assert(bits(s[j]) == bits(bender_wrap_number(wants[j])));
        assert(bender_unwrap_number(b->as.values[4]) == ((k>7 || (k==7 && after)) ? 52439 : 42));
    }
    /* Resume real VM execution from every test-only seam, including PC8
     * after the single committed store. Entrance fibers use the real stack. */
    for (int k=0; k<13; k++) for (int after=0; after<2; after++) {
        initcells(b,139968,3877,29573,42);
        BenderFiber *real=bender_fiber(native,64,0,NULL); bender_gcroot(bender_wrap_fiber(real));
        uint32_t *resume=native->def->bytecode;
        captured_test_pc=k; captured_test_after=after;
        assert(nx_1(real,native->def,&resume)==BENDER_NATIVE_VM);
        assert(resume==native->def->bytecode+k+after);
        bender_fiber_frame(real)->pc=resume;
        real->flags |= BENDER_FIBER_RESUME_NO_USEVAL | BENDER_FIBER_RESUME_NO_SKIP;
        /* Suppress new native entries; VM owns the remainder of the frame. */
        const BenderNativeCode *code=native->def->native_code; native->def->native_code=NULL;
        Bender result; assert(bender_continue(real,bender_wrap_nil(),&result)==BENDER_SIGNAL_OK);
        native->def->native_code=code;
        assert(bits(result)==bits(bender_wrap_number(52439.0/139968.0)));
        assert(bits(b->as.values[4])==bits(bender_wrap_number(52439)));
        bender_gcunroot(bender_wrap_fiber(real));
    }
    captured_test_pc=-1;
    /* Failed entry guard does not touch the pending environment or any slot. */
    Bender saved[4]; for (int i=0;i<4;i++) raw[BENDER_FRAME_SIZE+i]=saved[i]=bender_wrap_number(90+i);
    int32_t offset=b->offset; b->offset=-1; uint32_t *pc=native->def->bytecode;
    assert(nx_1(&f,native->def,&pc)==BENDER_NATIVE_VM && pc==native->def->bytecode && b->offset==-1);
    assert(!memcmp(saved,raw+BENDER_FRAME_SIZE,sizeof saved)); b->offset=offset;
    /* Nonfinite, out-of-domain and nonnumeric inputs must not mutate state. */
    for (int mode=0; mode<4; mode++) {
        initcells(b,139968,3877,29573,42);
        if (mode==0) b->as.values[1]=bender_wrap_number(INFINITY);
        if (mode==1) b->as.values[2]=bender_wrap_number(NAN);
        if (mode==2) b->as.values[3]=bender_wrap_number(1e101);
        if (mode==3) b->as.values[4]=bender_wrap_nil();
        Bender envsaved[5]; memcpy(envsaved,b->as.values,sizeof envsaved);
        memcpy(raw+BENDER_FRAME_SIZE,saved,sizeof saved); pc=native->def->bytecode;
        uint64_t count=nx_1_commits;
        assert(nx_1(&f,native->def,&pc)==BENDER_NATIVE_VM && pc==native->def->bytecode);
        assert(nx_1_commits==count && !memcmp(saved,raw+BENDER_FRAME_SIZE,sizeof saved));
        assert(!memcmp(envsaved,b->as.values,sizeof envsaved));
    }
    /* Actual same-fiber live-owner frame, then an overlapping callee frame. */
    Bender stack[32]; memset(stack,0,sizeof stack); BenderFiber live; memset(&live,0,sizeof live);
    BenderFuncEnv liveenv; memset(&liveenv,0,sizeof liveenv);
    BenderFuncDef ownerdef; memset(&ownerdef,0,sizeof ownerdef); ownerdef.slotcount=5;
    BenderFunction ownerfn; memset(&ownerfn,0,sizeof ownerfn); ownerfn.def=&ownerdef;
    BenderStackFrame *owner=(BenderStackFrame *)(stack+1), *callee=(BenderStackFrame *)(stack+12);
    owner->func=&ownerfn; owner->env=&liveenv; owner->prevframe=0;
    callee->func=native; callee->prevframe=5; live.data=stack; live.frame=16; live.capacity=32;
    liveenv.offset=5; liveenv.length=5; liveenv.as.fiber=&live;
    BenderFuncEnv *original_env=native->envs[0]; native->envs[0]=&liveenv;
    for (int j=0;j<5;j++) stack[5+j]=bender_wrap_number(j+1);
    pc=native->def->bytecode; assert(nx_1(&live,native->def,&pc)==BENDER_NATIVE_VM);
    assert(pc==native->def->bytecode+13 && bender_unwrap_number(stack[9])==1);
    liveenv.offset=5; liveenv.length=14; ownerdef.slotcount=14;
    Bender overlap[5]; for (int j=0;j<5;j++) stack[16+j]=overlap[j]=bender_wrap_number(j+1);
    pc=native->def->bytecode; uint64_t alias_before=nx_1_guards[2];
    assert(nx_1(&live,native->def,&pc)==BENDER_NATIVE_VM && pc==native->def->bytecode);
    STAT_ASSERT(nx_1_guards[2]==alias_before+1); (void)alias_before;
    assert(!memcmp(overlap,stack+16,sizeof overlap));
    /* Negative pending guard does not normalize; the VM does, in order. */
    liveenv.length=5; liveenv.offset=-5; ownerdef.slotcount=5;
    for (int j=0;j<5;j++) stack[5+j]=bender_wrap_number(j+1);
    pc=native->def->bytecode;
    assert(nx_1(&live,native->def,&pc)==BENDER_NATIVE_VM && pc==native->def->bytecode && liveenv.offset==-5);
    Bender result; assert(bender_pcall(native,0,NULL,&result,NULL)==BENDER_SIGNAL_OK);
    assert(liveenv.offset==5 && bender_unwrap_number(stack[9])==1);
    liveenv.offset=-6; liveenv.length=5;
    pc=native->def->bytecode;
    assert(nx_1(&live,native->def,&pc)==BENDER_NATIVE_VM && pc==native->def->bytecode && liveenv.offset==-6);
    assert(bender_pcall(native,0,NULL,&result,NULL)==BENDER_SIGNAL_ERROR);
    assert(liveenv.offset==0 && liveenv.length==0 && !liveenv.as.values);
    liveenv.offset=-6; liveenv.length=4; liveenv.as.fiber=&live;
    assert(bender_pcall(native,0,NULL,&result,NULL)==BENDER_SIGNAL_ERROR);
    assert(liveenv.offset==-6 && liveenv.length==4); /* index fails before normalization */
    native->envs[0]=original_env;
    puts("AI-authored captured-state production differential passed");
    bender_deinit(); return 0;
}

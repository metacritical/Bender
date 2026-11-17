/* AI-authored original-source CFG/state differential. No benchmark/timing.
 * Standalone descriptors and NORMAL callgraph descriptors coexist but only the
 * normal registry is published, after all explicit-registration cases finish. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static BenderFunction *targets[4];
static const int heads[] = {2,3,3,3}, latches[] = {12,15,14,12};
static const int counters[] = {3,3,5,4}, accumulators[] = {2,4,4,5};
static const char *names[] = {"branch-weighted","branch-extra","branch-copy","branch-root"};
static uint64_t hits[4], retired[4][64];
static int allowed = 1, overloads, tracing, unit_tracing, trace_count, trace[256];
static int target_index(BenderFuncDef *d) {
    for (int k = 0; k < 4; k++) if (targets[k] && targets[k]->def == d) return k;
    return -1;
}
static void source_hook(BenderFiber *f, BenderFuncDef *d, int pc) {
    int k = target_index(d);
    if (k < 0) return; /* Supplemental assembler witness is not source proof. */
    assert(pc == heads[k] && bender_fiber_frame(f)->func == targets[k]); hits[k]++;
}
static void source_retire(BenderFuncDef *d, int pc) {
    int k = target_index(d);
    if (unit_tracing) { assert(trace_count < 256); trace[trace_count++] = pc; }
    if (k >= 0) {
        assert(pc >= heads[k] && pc <= latches[k]); retired[k][pc]++;
        if (tracing) { assert(k == 0 && trace_count < 256); trace[trace_count++] = pc; }
    }
}
#define NX_SCALAR_LOOP_ENTER() (allowed)
#define BENDER_NATIVE_SCALAR_LOOP_HOOK(pc) source_hook(f,d,pc)
#define BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(pc) source_retire(d,pc)
#include NATIVE_SCALAR_RESIDENT_C
#include NATIVE_SCALAR_GENERIC_C
#include NATIVE_SCALAR_PIPELINE_C
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP)
#define EXPECT_RAW 1
#else
#define EXPECT_RAW 0
#endif
static const BenderNativeCode *resident[] = {&nx_300_code,&nx_301_code,&nx_302_code,&nx_303_code};
static const BenderNativeCode *generic[] = {&nx_310_code,&nx_311_code,&nx_312_code,&nx_313_code};
static Bender *slots(BenderFiber *f) { return f->data + f->frame; }
static int pc_of(BenderFiber *f) {
    BenderStackFrame *fr = bender_fiber_frame(f);
    return (int)(fr->pc - fr->func->def->bytecode);
}
static void same_value(Bender a, Bender b) {
    assert(bender_type(a) == bender_type(b));
    if (bender_checktype(a,BENDER_NUMBER)) {
        double x = bender_unwrap_number(a), y = bender_unwrap_number(b);
        assert(!memcmp(&x,&y,sizeof x)); /* signed zero and NaN payloads */
    } else assert(bender_equals(a,b));
}
static void same_state(int k, BenderFiber *a, BenderFiber *b) {
    assert(pc_of(a) == pc_of(b) && a->flags == b->flags);
    assert(a->frame == b->frame && a->stackstart == b->stackstart && a->stacktop == b->stacktop);
    for (int s = 0; s < targets[k]->def->slotcount; s++) same_value(slots(a)[s],slots(b)[s]);
}
static BenderFunction *lookup(BenderTable *env, const char *name) {
    Bender x; assert(bender_resolve(env,bender_csymbol(name),&x));
    assert(bender_checktype(x,BENDER_FUNCTION)); return bender_unwrap_function(x);
}
static char *read_source(const char *path) {
    FILE *fp = fopen(path,"rb"); assert(fp); assert(!fseek(fp,0,SEEK_END));
    long n = ftell(fp); assert(n >= 0); rewind(fp);
    char *s = malloc((size_t)n+1); assert(s);
    assert(fread(s,1,(size_t)n,fp) == (size_t)n); fclose(fp); s[n] = 0; return s;
}
static BenderTable *load(const char *source) {
    BenderTable *env = bender_core_env(NULL); bender_gcroot(bender_wrap_table(env));
    assert(bender_dostring(env,source,"native-scalar-loop.ben",NULL) == BENDER_SIGNAL_OK);
    for (int k = 0; k < 4; k++) targets[k] = lookup(env,names[k]);
    return env;
}
static void identity(BenderFunction *f, const BenderNativeCode *c) {
    BenderFuncDef *d = f->def;
    assert(d->flags == c->flags && d->arity == c->arity && d->slotcount == c->slotcount);
    assert(d->min_arity == c->min_arity && d->max_arity == c->max_arity);
    assert(d->bytecode_length == c->length && d->constants_length == c->constants_length);
    assert(!d->constants_length && !d->environments_length && !d->defs_length);
    assert(!memcmp(d->bytecode,c->words,(size_t)c->length*sizeof(uint32_t)));
    assert(bender_native_matches(d,c));
}
static void attach(int k, int mode) {
    targets[k]->def->native_code = NULL;
    if (mode) assert(bender_native_register(targets[k],mode == 1 ? generic[k] : resident[k]));
}
static void seed(int k, Bender s[16], double n, double scale) {
    for (int i = 0; i < 16; i++) s[i] = bender_wrap_number(0);
    s[0] = bender_wrap_number(n); s[1] = bender_wrap_number(scale);
    if (k == 2) { s[2] = bender_wrap_number(2); s[3] = s[1]; }
    s[counters[k]] = bender_wrap_number(0);
}
static BenderFiber *spawn(int k, int pc, const Bender *s) {
    int count = targets[k]->def->slotcount;
    for (int i = 0; i < count; i++) bender_gcroot(s[i]);
    BenderFiber *f = bender_fiber(targets[k],64,targets[k]->def->arity,s); assert(f);
    bender_gcroot(bender_wrap_fiber(f));
    memcpy(slots(f),s,(size_t)count*sizeof(Bender));
    for (int i = 0; i < count; i++) bender_gcunroot(s[i]);
    bender_fiber_frame(f)->pc = targets[k]->def->bytecode+pc; return f;
}
static void release(BenderFiber *f) { bender_gcunroot(bender_wrap_fiber(f)); }
static BenderNativeStep direct(int k, int mode, BenderFiber *f, int budget) {
    uint32_t *pc = bender_fiber_frame(f)->pc;
    bender_vm.quantum = budget != 0; bender_vm.quantum_remaining = budget;
    BenderNativeStep step = (mode == 1 ? generic[k] : resident[k])->execute(f,targets[k]->def,&pc);
    bender_fiber_frame(f)->pc = pc; bender_vm.quantum = 0; return step;
}
static void direct_pair(int k, int pc, Bender *s, int budget) {
    BenderFiber *g = spawn(k,pc,s), *r = spawn(k,pc,s);
    assert(direct(k,1,g,budget) == direct(k,2,r,budget)); same_state(k,g,r);
    bender_collect(); same_state(k,g,r); release(g); release(r);
}
static void root_cases(void) {
    Bender s[16];
    /* The only roots after spawning are full VM frame slots, not C locals. */
    for (int nonwrite = 0; nonwrite < 2; nonwrite++) {
        seed(3,s,nonwrite ? 5 : 0,-0.0);
        s[4] = bender_wrap_number(nonwrite ? 3 : -0.0);
        Bender root = bender_wrap_table(bender_table(1)); bender_gcroot(root);
        bender_table_put(bender_unwrap_table(root),bender_ckeywordv("alive"),bender_wrap_integer(73));
        s[3] = root;
        BenderFiber *g = spawn(3,3,s), *r = spawn(3,3,s);
        bender_gcunroot(root);
        uint64_t before = hits[3];
        assert(direct(3,1,g,0) == BENDER_NATIVE_VM);
        assert(direct(3,2,r,0) == BENDER_NATIVE_VM);
        assert((hits[3] > before) == (EXPECT_RAW && allowed));
        same_state(3,g,r); bender_collect(); same_state(3,g,r);
        same_value(slots(r)[3],root);
        assert(bender_unwrap_integer(bender_table_get(bender_unwrap_table(slots(r)[3]),
               bender_ckeywordv("alive"))) == 73);
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
        if (nonwrite) for (int budget=1;budget<=2;budget++) {
            BenderFiber *a=spawn(3,3,s), *b=spawn(3,3,s);
            BenderNativeStep sa=direct(3,1,a,budget), sb=direct(3,2,b,budget);
            assert(sa==sb); same_state(3,a,b); bender_collect(); same_state(3,a,b);
            same_value(slots(b)[3],root);
            if (sb==BENDER_NATIVE_INTERRUPT) {
                assert(pc_of(b)==12);
                assert(direct(3,1,a,0)==direct(3,2,b,0)); same_state(3,a,b);
                same_value(slots(b)[3],root); bender_collect(); same_state(3,a,b);
            }
            release(a); release(b);
        }
#endif
        release(g); release(r);
    }
    for (int k = 0; k < 3; k++) {
        seed(k,s,0,-0.0); s[resident[k]->slotcount-1] = bender_wrap_table(bender_table(1));
        direct_pair(k,heads[k],s,0); /* zero-trip unknown scratch remains boxed */
    }
}
/* Compare VM, generic descriptor, and resident descriptor on the SAME actual
 * source FuncDef, switching only its attachment before each resumed execution. */
static void vm_case(int k, int pc, Bender *s, int budget, int autosuspend, int mutate) {
    BenderFiber *f[3]; Bender out[3]; BenderSignal sig[3]; int done = 0, interrupts = 0;
    for (int m = 0; m < 3; m++) f[m] = spawn(k,pc,s);
    for (int resume = 0; resume < 128; resume++) {
        if (autosuspend && !resume) bender_interpreter_interrupt(NULL);
        for (int m = 0; m < 3; m++) {
            attach(k,m); overloads = 0;
            /* A budget of one can stop again at the same unretired latch.
             * Exercise it once, then release the quantum to guarantee progress. */
            int q = budget == 1 && resume ? 0 : budget;
            bender_vm.quantum = q != 0; bender_vm.quantum_inherit = q;
            sig[m] = bender_continue(f[m],bender_wrap_nil(),out+m);
            if (sig[m] == BENDER_SIGNAL_INTERRUPT) bender_collect();
            if (mutate && resume && sig[m] != BENDER_SIGNAL_INTERRUPT)
                assert(overloads == (mutate == 1 ? 1 : 0));
        }
        if (autosuspend && !resume) bender_interpreter_interrupt_handled(NULL);
        assert(sig[0] == sig[1] && sig[1] == sig[2]);
        same_value(out[0],out[1]); same_value(out[0],out[2]);
        if (sig[0] != BENDER_SIGNAL_INTERRUPT) {
            assert(sig[0] == (mutate == 2 ? BENDER_SIGNAL_ERROR : BENDER_SIGNAL_OK));
            if (sig[0] == BENDER_SIGNAL_ERROR) {
                if (mutate == 2) assert(k == 0 && pc_of(f[0]) == 7);
                same_state(k,f[0],f[1]); same_state(k,f[0],f[2]);
            }
            done = 1; break;
        }
        assert(pc_of(f[0]) == latches[k]);
        same_state(k,f[0],f[1]); same_state(k,f[0],f[2]); interrupts++;
        if (!resume && pc == 0 && !autosuspend) {
            same_value(slots(f[0])[counters[k]],bender_wrap_number(budget));
        }
        if (mutate && !resume) for (int m = 0; m < 3; m++) {
            if (mutate == 2) slots(f[m])[accumulators[k]] = bender_cstringv("bad accumulator");
            else {
                BenderTable *t = bender_table(1); bender_gcroot(bender_wrap_table(t));
                extern Bender scalar_add_once(int32_t,Bender *);
                bender_table_put(t,bender_ckeywordv("+"),bender_wrap_cfunction(scalar_add_once));
                slots(f[m])[accumulators[k]] = bender_wrap_table(t);
                bender_gcunroot(bender_wrap_table(t));
            }
        }
        bender_collect();
    }
    assert(done);
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
    if ((budget || autosuspend) && pc == 0) assert(interrupts > 0);
#else
    assert(interrupts == 0);
#endif
    bender_vm.quantum = 0; bender_vm.quantum_inherit = 0;
    for (int m = 0; m < 3; m++) release(f[m]);
}
Bender scalar_add_once(int32_t argc, Bender *argv) {
    assert(argc == 2); overloads++; double rhs = bender_getnumber(argv,1);
    bender_collect(); return bender_wrap_number(100+rhs);
}
static void retirement_oracle(void) {
    Bender s[16]; seed(0,s,4,0.25); BenderFiber *f = spawn(0,2,s);
    const int expected[] = {2,3,4,5,6,7,8,11,12, 2,3,4,5,6,7,8,11,12,
                            2,3,4,5,6,7,8,11,12, 2,3,4,5,9,10,11,12, 2,3};
    trace_count = 0; tracing = 1; assert(direct(0,2,f,0) == BENDER_NATIVE_VM); tracing = 0;
    assert(trace_count == (EXPECT_RAW ? (int)(sizeof expected/sizeof *expected) : 0));
    if (EXPECT_RAW) assert(!memcmp(trace,expected,sizeof expected));
    assert(pc_of(f) == 13); same_value(slots(f)[2],bender_wrap_number(0.0));
    same_value(slots(f)[3],bender_wrap_number(4)); release(f);
}
static void debug_boundaries(void) {
    Bender s[16], out; seed(0,s,6,0.25); BenderFunction *t=targets[0];
    uint32_t saved=t->def->bytecode[heads[0]];
    t->def->native_code=NULL; t->def->bytecode[heads[0]] |= 0x80;
    assert(!bender_native_register(t,resident[0]));
    t->def->bytecode[heads[0]]=saved; attach(0,2);
    BenderFiber *f=spawn(0,0,s); uint64_t before=hits[0];
    t->def->bytecode[heads[0]] |= 0x80;
    assert(bender_continue(f,bender_wrap_nil(),&out)==BENDER_SIGNAL_DEBUG);
    assert(pc_of(f)==heads[0] && hits[0]==before);
    t->def->bytecode[heads[0]]=saved;
    assert(bender_continue(f,bender_wrap_nil(),&out)==BENDER_SIGNAL_OK); release(f);
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
    attach(0,2); f=spawn(0,0,s); bender_vm.quantum=1; bender_vm.quantum_inherit=2;
    assert(bender_continue(f,bender_wrap_nil(),&out)==BENDER_SIGNAL_INTERRUPT);
    assert(pc_of(f)==latches[0]); bender_vm.quantum=0; bender_vm.quantum_inherit=0;
    saved=t->def->bytecode[latches[0]]; t->def->bytecode[latches[0]] |= 0x80;
    before=hits[0]; assert(bender_continue(f,bender_wrap_nil(),&out)==BENDER_SIGNAL_DEBUG);
    assert(pc_of(f)==latches[0] && hits[0]==before);
    t->def->bytecode[latches[0]]=saved;
    assert(bender_continue(f,bender_wrap_nil(),&out)==BENDER_SIGNAL_OK); release(f);
#endif
    t->def->native_code=NULL;
}
static void source_cases(void) {
    Bender s[16];
    for (int k = 0; k < 4; k++) {
        identity(targets[k],resident[k]); identity(targets[k],generic[k]);
        /* Full exact identity must reject stale original words and full flags. */
        uint32_t saved = targets[k]->def->bytecode[heads[k]];
        targets[k]->def->bytecode[heads[k]] ^= 1u<<16;
        targets[k]->def->native_code = NULL;
        assert(!bender_native_register(targets[k],resident[k]));
        targets[k]->def->bytecode[heads[k]] = saved;
        BenderNativeCode altered = *resident[k]; altered.flags ^= BENDER_FUNCDEF_FLAG_HASENVS;
        assert(!bender_native_matches(targets[k]->def,&altered));
        for (int pc = 0; pc < resident[k]->length; pc++) {
            seed(k,s,6,0.25); s[counters[k]] = bender_wrap_number(1);
            direct_pair(k,pc,s,0); vm_case(k,pc,s,0,0,0);
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
            direct_pair(k,pc,s,1); direct_pair(k,pc,s,2);
            vm_case(k,pc,s,1,0,0); vm_case(k,pc,s,2,0,0);
#endif
        }
        const double ns[] = {0,-0.0,1,6,4.5,-1,NAN,-INFINITY};
        const double scales[] = {0,-0.0,0.25,-0.5,DBL_MAX,INFINITY,-INFINITY,NAN};
        for (size_t i = 0; i < sizeof ns/sizeof *ns; i++)
            for (size_t j = 0; j < sizeof scales/sizeof *scales; j++) {
                seed(k,s,ns[i],scales[j]); vm_case(k,0,s,0,0,0);
            }
        /* Nonfinite carried state, not merely nonfinite source arguments. */
        for (size_t j = 0; j < sizeof scales/sizeof *scales; j++) {
            seed(k,s,6,0.25); s[accumulators[k]] = bender_wrap_number(scales[j]);
            vm_case(k,heads[k],s,0,0,0);
        }
        for (int b = 1; b <= 2; b++) { seed(k,s,8,-0.25); vm_case(k,0,s,b,0,0); }
        seed(k,s,8,0.25); vm_case(k,0,s,2,1,0);
        uint64_t before = hits[k];
        allowed = 0; seed(k,s,6,0.25); vm_case(k,0,s,0,0,0);
        assert(hits[k] == before); allowed = 1;
    }
    root_cases(); retirement_oracle(); debug_boundaries();
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
    seed(0,s,6,0.25); vm_case(0,0,s,1,0,1);
    seed(0,s,6,0.25); vm_case(0,0,s,1,0,2);
#endif
    for (int k = 0; k < 4; k++) {
        assert((hits[k] > 0) == EXPECT_RAW);
        if (EXPECT_RAW) for (int pc = heads[k]; pc <= latches[k]; pc++) assert(retired[k][pc] > 0);
        printf("scalar source %s raw=%llu original-PC-retirement-covered\n",names[k],(unsigned long long)hits[k]);
        targets[k]->def->native_code = NULL;
    }
}
static void supplemental_copies(void) {
    /* Explicitly a unit-only assembled FuncDef, never reported as source proof. */
    const BenderNativeCode *r = &nx_304_code, *g = &nx_314_code;
    BenderFuncDef *d = bender_funcdef_alloc();
    d->flags=r->flags; d->arity=d->min_arity=d->max_arity=2; d->slotcount=9;
    d->bytecode_length=r->length; d->bytecode=bender_malloc((size_t)r->length*sizeof(uint32_t));
    memcpy(d->bytecode,r->words,(size_t)r->length*sizeof(uint32_t));
    BenderFunction *fn = bender_thunk(d); bender_gcroot(bender_wrap_function(fn));
    Bender s[9]; for (int i=0;i<9;i++) s[i]=bender_wrap_number(0);
    s[0]=bender_wrap_number(6); s[1]=bender_wrap_number(-0.25);
    BenderFiber *a=bender_fiber(fn,64,2,s); assert(a); bender_gcroot(bender_wrap_fiber(a));
    BenderFiber *b=bender_fiber(fn,64,2,s); assert(b); bender_gcroot(bender_wrap_fiber(b));
    memcpy(slots(a),s,sizeof s); memcpy(slots(b),s,sizeof s);
    uint32_t *pa=d->bytecode,*pb=d->bytecode;
    assert(g->execute(a,d,&pa) == r->execute(b,d,&pb)); assert(pa==pb);
    for (int i=0;i<9;i++) same_value(slots(a)[i],slots(b)[i]);
    same_value(slots(a)[2],bender_wrap_number(-3.75));
    release(a); release(b); bender_gcunroot(bender_wrap_function(fn));
}
static void raw_units(void) {
    const BenderNativeCode *rs[]={&nx_305_code,&nx_306_code,&nx_307_code,&nx_308_code};
    const BenderNativeCode *gs[]={&nx_315_code,&nx_316_code,&nx_317_code,&nx_318_code};
    for (int k=0;k<4;k++) {
        BenderFuncDef *d=bender_funcdef_alloc(); const BenderNativeCode *r=rs[k],*g=gs[k];
        d->flags=r->flags; d->arity=d->min_arity=d->max_arity=2; d->slotcount=r->slotcount;
        d->bytecode_length=r->length; d->bytecode=bender_malloc((size_t)r->length*sizeof(uint32_t));
        memcpy(d->bytecode,r->words,(size_t)r->length*sizeof(uint32_t));
        BenderFunction *fn=bender_thunk(d); bender_gcroot(bender_wrap_function(fn));
        for (int budget=0;budget<=2;budget++) {
            Bender s[9]; for (int i=0;i<9;i++) s[i]=bender_wrap_number(0);
            s[0]=bender_wrap_number(3); s[1]=bender_wrap_number(k ? DBL_MAX : 0.25);
            s[2]=bender_wrap_number(k==2 ? -DBL_MAX : k ? DBL_MAX : 0);
            BenderFiber *a=bender_fiber(fn,64,2,s); assert(a); bender_gcroot(bender_wrap_fiber(a));
            BenderFiber *b=bender_fiber(fn,64,2,s); assert(b); bender_gcroot(bender_wrap_fiber(b));
            memcpy(slots(a),s,(size_t)d->slotcount*sizeof(Bender));
            memcpy(slots(b),s,(size_t)d->slotcount*sizeof(Bender));
            uint32_t *pa=d->bytecode,*pb=d->bytecode;
            bender_vm.quantum=budget!=0; bender_vm.quantum_remaining=budget;
            BenderNativeStep sa=g->execute(a,d,&pa);
            bender_vm.quantum_remaining=budget; trace_count=0; unit_tracing=1;
            BenderNativeStep sb=r->execute(b,d,&pb); unit_tracing=0; bender_vm.quantum=0;
            assert(sa==sb && pa==pb && a->flags==b->flags);
            for (int i=0;i<d->slotcount;i++) same_value(slots(a)[i],slots(b)[i]);
            if (!k && EXPECT_RAW && !budget) {
                const int expected[]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,
                     0,1,2,3,4,5,6,7,8,9,10,11,12,13,
                     0,1,2,3,4,5,6,7,8,9,10,11,12,13};
                assert(trace_count==(int)(sizeof expected/sizeof *expected));
                assert(!memcmp(trace,expected,sizeof expected));
                same_value(slots(b)[6],bender_wrap_true()); same_value(slots(b)[7],bender_wrap_true());
            }
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
            if (!k && budget) {
                assert(sa==BENDER_NATIVE_INTERRUPT && pa==d->bytecode+13);
                same_value(slots(b)[3],bender_wrap_number(budget));
            }
#endif
            if (k && EXPECT_RAW) {
                /* Nonfinite result must fall back BEFORE retiring arithmetic
                 * PC2. Generic does it exactly once in the same invocation. */
                for (int i=0;i<trace_count;i++) assert(trace[i]!=2);
            }
            bender_collect(); release(a); release(b);
        }
        bender_gcunroot(bender_wrap_function(fn));
    }
}
static void normal_pipeline(const char *source) {
    BenderTable *env = load(source);
    for (int k=0;k<4;k++) assert(!targets[k]->def->native_code);
    native_init(env); assert(bender_native_registry_count() > 0);
    uint64_t before[4]; for (int k=0;k<4;k++) before[k]=hits[k];
    BenderFunction *caller=lookup(env,"scalar-source-caller");
    BenderFiber *f=bender_fiber(caller,64,0,NULL); assert(f); bender_gcroot(bender_wrap_fiber(f));
    Bender out; assert(bender_continue(f,bender_wrap_nil(),&out)==BENDER_SIGNAL_OK);
    same_value(out,bender_wrap_true()); release(f);
    for (int k=0;k<4;k++) {
        const BenderNativeCode *c=targets[k]->def->native_code;
        assert(c && c!=resident[k] && c!=generic[k]); identity(targets[k],c);
        assert((hits[k]>before[k]) == EXPECT_RAW);
        printf("scalar NORMAL pipeline exact-target %s raw=%llu\n",names[k],(unsigned long long)(hits[k]-before[k]));
    }
    bender_gcunroot(bender_wrap_table(env));
}
int main(int argc,char **argv) {
    assert(argc==2); char *source=read_source(argv[1]); bender_init();
    bender_vm.quantum=0; BenderTable *env=load(source);
    assert(bender_native_registry_count()==0);
    source_cases(); supplemental_copies(); raw_units(); normal_pipeline(source);
    bender_gcunroot(bender_wrap_table(env)); free(source); bender_deinit();
    puts("scalar source/VM/generic/raw original-state correctness passed"); return 0;
}

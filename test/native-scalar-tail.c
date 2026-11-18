/* AI-authored exact-source scalar loop-tail differential. Correctness only. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static BenderFunction *targets[2];
static const char *names[2]={"residency-tail-linear","residency-tail-branch"};
static const int heads[2]={2,3}, latches[2]={8,16}, tails[2]={9,17};
static uint64_t tail_hits[2], retired[2][32];
static int trace_on, trace_n, trace_pc[256];
static int target_index(BenderFuncDef *d) {
    for (int k=0;k<2;k++) if (targets[k] && targets[k]->def==d) return k;
    return -1;
}
static void tail_hook(BenderFiber *f,BenderFuncDef *d,int pc) {
    int k=target_index(d); if (k<0) return;
    assert(pc==tails[k]); assert(bender_fiber_frame(f)->func==targets[k]); tail_hits[k]++;
}
static void retire_hook(BenderFuncDef *d,int pc) {
    int k=target_index(d); if (k<0) return;
    assert(pc>=heads[k] && pc<32); retired[k][pc]++;
    if (trace_on) { assert(trace_n<256); trace_pc[trace_n++]=pc; }
}
#define NX_SCALAR_LOOP_ENTER() 1
#define BENDER_NATIVE_SCALAR_TAIL_HOOK(pc) tail_hook(f,d,pc)
#define BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(pc) retire_hook(d,pc)
#include TAIL_C
#include LOOP_C
#ifdef PIPELINE_C
#include PIPELINE_C
#endif

#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP) && (!defined(BENDER_NATIVE_SCALAR_LOOP_TAIL) || BENDER_NATIVE_SCALAR_LOOP_TAIL)
#define EXPECT_TAIL 1
#else
#define EXPECT_TAIL 0
#endif
static const BenderNativeCode *tail_code[2]={&nx_800_code,&nx_801_code};
static const BenderNativeCode *loop_code[2]={&nx_810_code,&nx_811_code};
static Bender *slots(BenderFiber *f) { return f->data+f->frame; }
static int pc_of(BenderFiber *f) { BenderStackFrame *x=bender_fiber_frame(f); return (int)(x->pc-x->func->def->bytecode); }
static void same_value(Bender a,Bender b) {
    assert(bender_type(a)==bender_type(b));
    if (bender_checktype(a,BENDER_NUMBER)) { double x=bender_unwrap_number(a),y=bender_unwrap_number(b); assert(!memcmp(&x,&y,sizeof x)); }
    else assert(bender_equals(a,b));
}
static void same_state(int k,BenderFiber *a,BenderFiber *b) {
    assert(pc_of(a)==pc_of(b) && a->flags==b->flags);
    assert(a->frame==b->frame && a->stackstart==b->stackstart && a->stacktop==b->stacktop);
    for (int i=0;i<targets[k]->def->slotcount;i++) same_value(slots(a)[i],slots(b)[i]);
}
static BenderFunction *lookup(BenderTable *e,const char *n) { Bender x; assert(bender_resolve(e,bender_csymbol(n),&x)); return bender_unwrap_function(x); }
static char *read_source(const char *p) {
    FILE *f=fopen(p,"rb"); assert(f && !fseek(f,0,SEEK_END)); long n=ftell(f); assert(n>=0); rewind(f);
    char *s=malloc((size_t)n+1); assert(s && fread(s,1,(size_t)n,f)==(size_t)n); fclose(f); s[n]=0; return s;
}
static BenderTable *load(const char *s) {
    BenderTable *e=bender_core_env(NULL); bender_gcroot(bender_wrap_table(e));
    assert(bender_dostring(e,s,"native-scalar-tail.ben",NULL)==BENDER_SIGNAL_OK);
    for (int k=0;k<2;k++) targets[k]=lookup(e,names[k]); return e;
}
static void identity(int k,const BenderNativeCode *c) {
    BenderFuncDef *d=targets[k]->def;
    assert(d->flags==c->flags && d->arity==c->arity && d->slotcount==c->slotcount);
    assert(d->bytecode_length==c->length && !memcmp(d->bytecode,c->words,(size_t)c->length*sizeof(uint32_t)));
    assert(bender_native_matches(d,c));
}
static BenderFiber *spawn(int k,double n,double a,double step) {
    Bender argv[3]={bender_wrap_number(n),bender_wrap_number(a),bender_wrap_number(step)};
    BenderFiber *f=bender_fiber(targets[k],64,3,argv); assert(f); bender_gcroot(bender_wrap_fiber(f)); return f;
}
static void release(BenderFiber *f) { bender_gcunroot(bender_wrap_fiber(f)); }
static void attach(int k,int mode) {
    targets[k]->def->native_code=NULL;
    if (mode) assert(bender_native_register(targets[k],mode==1 ? loop_code[k] : tail_code[k]));
}
/* VM, loop-only descriptor, and extended-tail descriptor always execute the same
 * actual source FuncDef. Interrupt comparison includes original PC and all slots. */
static void differential(int k,double n,double a,double step,int budget,int autosuspend) {
    BenderFiber *f[3]; Bender out[3]; BenderSignal sig[3]; int done=0,interrupts=0;
    for (int m=0;m<3;m++) f[m]=spawn(k,n,a,step);
    for (int resume=0;resume<128;resume++) {
        if (autosuspend && !resume) bender_interpreter_interrupt(NULL);
        for (int m=0;m<3;m++) {
            attach(k,m); int q=(budget==1 && resume) ? 0 : budget;
            bender_vm.quantum=q!=0; bender_vm.quantum_inherit=q;
            sig[m]=bender_continue(f[m],bender_wrap_nil(),out+m);
        }
        if (autosuspend && !resume) bender_interpreter_interrupt_handled(NULL);
        assert(sig[0]==sig[1] && sig[1]==sig[2]); same_value(out[0],out[1]); same_value(out[0],out[2]);
        if (sig[0]!=BENDER_SIGNAL_INTERRUPT) { assert(sig[0]==BENDER_SIGNAL_OK); done=1; break; }
        same_state(k,f[0],f[1]); same_state(k,f[0],f[2]);
        assert(pc_of(f[0])==latches[k]); interrupts++; bender_collect();
    }
    assert(done);
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
    if (budget || autosuspend) assert(interrupts>0);
#else
    assert(!interrupts);
#endif
    bender_vm.quantum=0; bender_vm.quantum_inherit=0; for (int m=0;m<3;m++) release(f[m]);
}
static void direct_observation(int k) {
    BenderFiber *a=spawn(k,4,2,1),*b=spawn(k,4,2,1); uint32_t *pa=targets[k]->def->bytecode,*pb=pa;
    trace_n=0; trace_on=1; bender_vm.quantum=0;
    BenderNativeStep sa=tail_code[k]->execute(a,targets[k]->def,&pa); trace_on=0;
    int nt=trace_n, observed[256]; memcpy(observed,trace_pc,(size_t)nt*sizeof(int));
    trace_n=0; trace_on=1; BenderNativeStep sb=loop_code[k]->execute(b,targets[k]->def,&pb); trace_on=0;
    assert(sa==sb && sa==BENDER_NATIVE_VM);
    if (EXPECT_TAIL) {
        /* The positive linear witness returns from its first arm; the
         * negative branch witness returns from the later arm. */
        assert(pa==targets[k]->def->bytecode+tails[k]+(k==0 ? 3 : 5));
        /* The old clone flushes into the generic native epilogue, whose
         * executor still reaches the same unexecuted return. */
        assert(pa==pb && nt>trace_n);
        for (int slot=0;slot<targets[k]->def->slotcount;slot++)
            same_value(slots(a)[slot],slots(b)[slot]);
        /* The extended tier preserves the canonical loop retirement prefix,
         * then observes each original tail PC rather than synthetic positions. */
        assert(!memcmp(observed,trace_pc,(size_t)trace_n*sizeof(int)));
        for (int i=trace_n;i<nt;i++) assert(observed[i]>=tails[k] && observed[i]<tail_code[k]->length);
        assert(observed[trace_n]==tails[k]);
    } else { assert(pa==pb && nt==trace_n && !memcmp(observed,trace_pc,(size_t)nt*sizeof(int))); }
    release(a); release(b);
}
static void cases(void) {
    const double rows[][3]={{0,7,3},{1,7,3},{4,2,1},{0,DBL_MAX,DBL_MAX},{1,1,DBL_MAX},{1,-1,-DBL_MAX}};
    for (int k=0;k<2;k++) {
        identity(k,tail_code[k]); identity(k,loop_code[k]); direct_observation(k);
        for (size_t i=0;i<sizeof rows/sizeof *rows;i++) differential(k,rows[i][0],rows[i][1],rows[i][2],0,0);
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
        differential(k,8,2,1,1,0); differential(k,8,2,1,2,0); differential(k,8,2,1,2,1);
#endif
        assert((tail_hits[k]>0)==EXPECT_TAIL);
        for (int pc=heads[k];pc<=latches[k];pc++) assert(retired[k][pc]>0 || !EXPECT_TAIL);
        targets[k]->def->native_code=NULL;
        printf("scalar-tail source %s tail=%llu exact-PC/frame/slots/result covered\n",names[k],(unsigned long long)tail_hits[k]);
    }
}
#ifdef PIPELINE_C
static void pipeline(const char *source) {
    BenderTable *e=load(source); uint64_t before[2]={tail_hits[0],tail_hits[1]}; native_init(e);
    BenderFunction *caller=lookup(e,"residency-tail-source-caller"); BenderFiber *f=bender_fiber(caller,64,0,NULL); Bender out;
    assert(f); bender_gcroot(bender_wrap_fiber(f)); assert(bender_continue(f,bender_wrap_nil(),&out)==BENDER_SIGNAL_OK); same_value(out,bender_wrap_true()); release(f);
    for (int k=0;k<2;k++) { assert(targets[k]->def->native_code); assert((tail_hits[k]>before[k])==EXPECT_TAIL); }
    bender_gcunroot(bender_wrap_table(e));
}
#endif
int main(int argc,char **argv) {
    assert(argc==2); char *source=read_source(argv[1]); bender_init(); bender_vm.quantum=0; bender_vm.quantum_inherit=0;
    BenderTable *e=load(source);
    cases();
#ifdef PIPELINE_C
    pipeline(source);
#endif
    bender_gcunroot(bender_wrap_table(e)); free(source); bender_deinit(); puts("scalar loop-tail exact-source correctness passed"); return 0;
}

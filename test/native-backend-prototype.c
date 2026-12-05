/* AI-authored offline correctness harness, user-directed. No timing. */
#include "state.h"
#include "fiber.h"
#include "native-backend-state.h"
#include <assert.h>
#include <fenv.h>
#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef NDEBUG
#error correctness harness requires assertions
#endif
#include NATIVE_BACKEND_GLUE

enum { NB_CASES = sizeof generic / sizeof generic[0] };
static BenderFunction *targets[NB_CASES];
static const char *names[]={"branch-weighted","branch-extra","branch-copy","branch-root"};
static const int counters[]={3,3,5,4,3,3,3,3,3,4,3};
static const int accumulators[]={2,4,4,5,2,2,2,2,2};
static uint64_t coverage[NB_CASES][64], cases;
static int status_seen[3];
static Bender heap_root;
static int last_remaining, autosuspend_case, frame_only_case;
#ifdef NB_MANDEL
static uint64_t last_retired;
#endif
#ifdef NB_ABI_TEST
extern int nb_abi_canary(BenderNativeBackendRegion,BenderNativeBackendState *,int (*)(int));
#endif
#ifdef NB_RAW
#if !defined(NB_ABI_TEST)
#error raw-region correctness harness requires the arm64 macOS ABI canary
#endif
#include "native-backend-map.h"
#ifdef NB_CLOBBER_POLL
extern int nb_clobber_poll(int);
#define NB_RAW_POLL nb_clobber_poll
#else
#define NB_RAW_POLL bender_native_poll
#endif
enum { NB_RAW_INDEX = 3, NB_BACKENDS = NB_RAW_INDEX + NB_RAW_VARIANTS };
#else
enum { NB_BACKENDS = 3 };
#endif
static Bender *slots(BenderFiber *f) { return f->data+f->frame; }
static int pc_of(BenderFiber *f) {
    BenderStackFrame *fr=bender_fiber_frame(f);
    return (int)(fr->pc-fr->func->def->bytecode);
}
static void same_value(Bender a,Bender b) {
    assert(bender_type(a)==bender_type(b));
    if (bender_checktype(a,BENDER_NUMBER)) {
        double x=bender_unwrap_number(a),y=bender_unwrap_number(b);
        assert(!memcmp(&x,&y,sizeof x));
    } else assert(bender_equals(a,b));
}
static void same_frame(int k,BenderFiber *a,BenderFiber *b) {
    assert(pc_of(a)==pc_of(b) && a->flags==b->flags);
    assert(a->frame==b->frame && a->stackstart==b->stackstart && a->stacktop==b->stacktop);
    for(int i=0;i<targets[k]->def->slotcount;i++) same_value(slots(a)[i],slots(b)[i]);
}
static void same_observation(const BenderNativeBackendState *a,const BenderNativeBackendState *b) {
    assert(a->resume==b->resume && a->status==b->status);
    assert(a->ticks==b->ticks && a->edges==b->edges);
    assert(!memcmp(a->retired,b->retired,sizeof a->retired));
}
static void same_raw(const BenderNativeBackendState *a,const BenderNativeBackendState *b) {
    same_observation(a,b);
    for(int i=0;i<64;i++) {
        assert(a->tag[i]==b->tag[i] && a->dirty[i]==b->dirty[i]);
        assert(a->tag[i]<=3 && a->dirty[i]<=1);
        if(a->tag[i]==BENDER_NATIVE_BACKEND_NUMBER)
            assert(!memcmp(a->n+i,b->n+i,sizeof(double)));
        if(a->tag[i]==BENDER_NATIVE_BACKEND_BOOL) {
            assert(a->b[i]<=1 && b->b[i]<=1); assert(a->b[i]==b->b[i]);
        }
        /* Inactive n/b payloads are deliberately not language semantics. */
    }
}
static BenderFunction *lookup(BenderTable *env,const char *name) {
    Bender x; assert(bender_resolve(env,bender_csymbol(name),&x));
    assert(bender_checktype(x,BENDER_FUNCTION)); return bender_unwrap_function(x);
}
static char *read_source(const char *path) {
    FILE *fp=fopen(path,"rb"); assert(fp); assert(!fseek(fp,0,SEEK_END));
    long n=ftell(fp); assert(n>=0); rewind(fp);
    char *s=malloc((size_t)n+1); assert(s);
    assert(fread(s,1,(size_t)n,fp)==(size_t)n); fclose(fp); s[n]=0; return s;
}
static BenderFiber *spawn(int k,const Bender *s,int pc) {
    BenderFuncDef *d=targets[k]->def;
    for(int i=0;i<d->slotcount;i++) bender_gcroot(s[i]);
    BenderFiber *f=bender_fiber(targets[k],64,d->arity,s); assert(f);
    bender_gcroot(bender_wrap_fiber(f));
    memcpy(slots(f),s,(size_t)d->slotcount*sizeof(Bender));
    bender_fiber_frame(f)->pc=d->bytecode+pc;
    for(int i=0;i<d->slotcount;i++) bender_gcunroot(s[i]);
    return f;
}
static void release(BenderFiber *f) { bender_gcunroot(bender_wrap_fiber(f)); }
static void poll_budget(int q) {
    bender_vm.quantum=q!=0; bender_vm.quantum_remaining=q; bender_vm.quantum_inherit=q;
}
static BenderNativeStep generic_step(int k,BenderFiber *f,int q) {
    uint32_t *pc=bender_fiber_frame(f)->pc; poll_budget(q);
    BenderNativeStep r=generic[k]->execute(f,targets[k]->def,&pc);
    bender_fiber_frame(f)->pc=pc; last_remaining=bender_vm.quantum_remaining;
    poll_budget(0); return r;
}
static void seed(int k,Bender *s,double n,double scale) {
    for(int i=0;i<16;i++) s[i]=bender_wrap_number(0);
    s[0]=bender_wrap_number(n); s[1]=bender_wrap_number(scale);
    if(k==2) { s[2]=bender_wrap_number(2); s[3]=s[1]; }
    if(k==3) { s[2]=heap_root; s[3]=heap_root; }
    if(k==4) s[6]=s[1];
    s[counters[k]]=bender_wrap_number(0);
}
static void raw_call(int k,int m,BenderNativeBackendState *state,int budget) {
    struct Canary { uint64_t pre[2]; BenderNativeBackendState state; uint64_t post[2]; } box;
    box.pre[0]=UINT64_C(0x123456789abcdef0); box.pre[1]=~box.pre[0];
    box.post[0]=UINT64_C(0xfedcba9876543210); box.post[1]=~box.post[0];
    box.state=*state; poll_budget(budget);
#ifdef NB_ABI_TEST
#ifdef NB_RAW
    if(m>=NB_RAW_INDEX) {
        NBRawRegion raw=nb_raw_functions[m-NB_RAW_INDEX][k];
        BenderNativeBackendRegion entry;
        _Static_assert(sizeof entry == sizeof raw, "canary pointer layout");
        memcpy(&entry,&raw,sizeof entry);
        assert(nb_abi_canary(entry,&box.state,NB_RAW_POLL));
    }
    else
#endif
    assert(nb_abi_canary(regions[k][m],&box.state,NULL));
#else
    regions[k][m](&box.state);
#endif
    last_remaining=bender_vm.quantum_remaining; poll_budget(0);
    assert(box.pre[0]==UINT64_C(0x123456789abcdef0) && box.pre[1]==~box.pre[0]);
    assert(box.post[0]==UINT64_C(0xfedcba9876543210) && box.post[1]==~box.post[0]);
    *state=box.state;
}
static void finish_vm(BenderFiber *f,Bender *out) {
    poll_budget(0); assert(bender_continue(f,bender_wrap_nil(),out)==BENDER_SIGNAL_OK);
}
static Bender run_case(int k,const Bender *s,int budget) {
    BenderNativeBackendState initial,obs={0},states[NB_BACKENDS];
    assert(prepare(k,s,&initial));
    BenderFiber *ref=spawn(k,s,heads[k]), *oracle=spawn(k,s,heads[k]);
    BenderFiber *vm=spawn(k,s,heads[k]), *frames[NB_BACKENDS];
    for(int m=0;m<NB_BACKENDS;m++) frames[m]=spawn(k,s,heads[k]);
    if(frame_only_case) bender_gcunroot(heap_root); /* Only rooted VM frames retain it. */
    if(autosuspend_case) bender_interpreter_interrupt(NULL);
    poll_budget(budget); references[k](slots(ref),&obs);
    int remaining=bender_vm.quantum_remaining; poll_budget(0);
    if(autosuspend_case) assert(remaining==budget); /* auto_suspend short-circuits decrement */
    assert(obs.status<=2); status_seen[obs.status]=1;
    bender_fiber_frame(ref)->pc=targets[k]->def->bytecode+obs.resume;
    for(int m=0;m<NB_BACKENDS;m++) {
        states[m]=initial; raw_call(k,m,&states[m],budget);
        assert(last_remaining==remaining);
        same_observation(&obs,&states[m]);
        if(m) same_raw(states,states+m);
        flush(k,slots(frames[m]),states+m);
        bender_fiber_frame(frames[m])->pc=targets[k]->def->bytecode+states[m].resume;
        same_frame(k,ref,frames[m]);
    }
    uint64_t retired=0;
    for(int pc=0;pc<64;pc++) {
        /* All cases are tiny: additions provably remain far below UINT64_MAX. */
        assert(obs.retired[pc]<10000); retired+=obs.retired[pc];
        coverage[k][pc]+=obs.retired[pc];
    }
    assert(obs.ticks<10000 && obs.edges<100 && retired<=obs.ticks);
#ifdef NB_MANDEL
    last_retired=retired;
#endif
    if(obs.status==BENDER_NATIVE_BACKEND_INTERRUPT) {
        assert(obs.resume==(uint32_t)latches[k]);
        if(BACKEND_OBSERVE) assert(retired+1==obs.ticks && obs.edges>0);
        else assert(retired==0 && obs.ticks==0 && obs.edges==0);
        assert(generic_step(k,oracle,budget)==BENDER_NATIVE_INTERRUPT);
        assert(last_remaining==remaining);
        same_frame(k,oracle,ref);
        bender_collect();
        for(int m=0;m<NB_BACKENDS;m++) same_frame(k,oracle,frames[m]);
    } else if(obs.status==BENDER_NATIVE_BACKEND_NONFINITE) {
        assert(obs.resume>=(uint32_t)heads[k] && obs.resume<=(uint32_t)latches[k]);
        assert(retired==obs.ticks); /* failed arithmetic is unticked/unretired */
    } else {
        assert(obs.resume>(uint32_t)latches[k]); assert(retired==obs.ticks);
    }
    if(autosuspend_case) bender_interpreter_interrupt_handled(NULL);
    if(frame_only_case) {
        bender_collect();
        same_value(slots(frames[0])[3],heap_root);
        bender_gcroot(heap_root); /* Frames kept the root alive over collection. */
    }
    /* The generic descriptor executes outside-region instructions (e.g. the
     * branch-extra add) only AFTER comparing the exact region frontier. */
    BenderNativeStep expected=generic_step(k,oracle,0);
    assert(expected==BENDER_NATIVE_VM);
    assert(generic_step(k,ref,0)==expected);
    same_frame(k,oracle,ref);
    for(int m=0;m<NB_BACKENDS;m++) {
        assert(generic_step(k,frames[m],0)==expected); same_frame(k,oracle,frames[m]);
    }
    bender_collect();
    for(int m=0;m<NB_BACKENDS;m++) same_frame(k,oracle,frames[m]);
    Bender answer,actual; finish_vm(vm,&answer); finish_vm(oracle,&actual); same_value(answer,actual);
    finish_vm(ref,&actual); same_value(answer,actual);
    for(int m=0;m<NB_BACKENDS;m++) { finish_vm(frames[m],&actual); same_value(answer,actual); release(frames[m]); }
    release(ref); release(oracle); release(vm); cases++;
    return answer;
}
static int prepare_entry(int k,BenderFiber *f,BenderNativeBackendState *st) {
    BenderFuncDef *d=targets[k]->def;
    if(pc_of(f)!=heads[k] || !bender_native_matches(d,generic[k])) return 0;
    for(int pc=0;pc<d->bytecode_length;pc++) if(d->bytecode[pc]&0x80) return 0;
    return prepare(k,slots(f),st);
}
static void reentry_and_oracle(void) {
    Bender s[16]; seed(0,s,4,0.25);
    for(int m=0;m<NB_BACKENDS;m++) {
        BenderNativeBackendState st; assert(prepare(0,s,&st)); raw_call(0,m,&st,0);
        if(BACKEND_OBSERVE) {
            const uint64_t expected[64]={[2]=5,[3]=5,[4]=4,[5]=4,[6]=3,[7]=3,[8]=3,
                                        [9]=1,[10]=1,[11]=4,[12]=4};
            assert(st.ticks==37 && st.edges==4 && st.resume==13 && st.status==0);
            assert(!memcmp(st.retired,expected,sizeof expected));
        } else assert(!st.ticks && !st.edges);
    }
    BenderFiber *f=spawn(0,s,heads[0]); BenderNativeBackendState st;
    assert(prepare_entry(0,f,&st)); raw_call(0,0,&st,1); flush(0,slots(f),&st);
    bender_fiber_frame(f)->pc=targets[0]->def->bytecode+st.resume;
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
    assert(st.status==2); assert(!prepare_entry(0,f,&st)); /* original jump is not a header */
#endif
    /* Re-entry always reconstructs raw values from the current rooted frame,
     * never from a pre-interrupt snapshot. Emulate the committed latch target. */
    bender_fiber_frame(f)->pc=targets[0]->def->bytecode+heads[0];
    slots(f)[2]=bender_wrap_number(123); bender_collect();
    memset(&st,0xa5,sizeof st); assert(prepare_entry(0,f,&st)); assert(st.n[2]==123);
    slots(f)[2]=heap_root; bender_collect(); assert(!prepare_entry(0,f,&st));
    same_value(slots(f)[2],heap_root);
    slots(f)[2]=bender_wrap_number(0);
    uint32_t saved=targets[0]->def->bytecode[heads[0]];
    targets[0]->def->bytecode[heads[0]]|=0x80;
    assert(!prepare_entry(0,f,&st)); /* breakpoint bypasses raw call completely */
    targets[0]->def->bytecode[heads[0]]=saved;
    assert(prepare_entry(0,f,&st)); release(f);
}
static void guards(int k) {
    Bender s[16],before[16]; seed(k,s,6,0.25);
    Bender bad[]={bender_wrap_nil(),bender_wrap_false(),heap_root,
                  bender_wrap_number(NAN),bender_wrap_number(INFINITY),bender_wrap_number(-INFINITY)};
    int guarded=0;
    for(int slot=0;slot<targets[k]->def->slotcount;slot++) {
        Bender old=s[slot]; s[slot]=bender_wrap_nil();
        BenderNativeBackendState scratch;
        if(!prepare(k,s,&scratch)) {
            guarded++;
            for(size_t v=0;v<sizeof bad/sizeof *bad;v++) {
                s[slot]=bad[v]; memcpy(before,s,sizeof s);
                memset(&scratch,0xa5,sizeof scratch);
                assert(!prepare(k,s,&scratch));
                for(int i=0;i<16;i++) same_value(before[i],s[i]);
            }
        }
        s[slot]=old;
    }
    assert(guarded>0);
}
static void floating_environment(void) {
    assert(fegetround()==FE_TONEAREST);
#if defined(__aarch64__) || defined(__arm64__)
    uint64_t fpcr; __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    /* Initial prototypes require default IEEE binary64, no flush-to-zero,
     * default-NaN mode, alternative rounding, or enabled exception traps. */
    assert(!(fpcr&((UINT64_C(3)<<22)|(UINT64_C(1)<<24)|(UINT64_C(1)<<25)|(UINT64_C(31)<<8)|(UINT64_C(1)<<15))));
#endif
}
#ifdef NB_MANDEL
static void check_mandel(BenderTable *env,const char *path) {
    char *source=read_source(path);
    assert(bender_dostring(env,source,"native-backend-canonical-mandel.ben",NULL)==BENDER_SIGNAL_OK);
    free(source);
    const int k=9;
    targets[k]=lookup(env,"mandel");
    BenderFuncDef *d=targets[k]->def;
    assert(!d->native_code && bender_native_matches(d,generic[k]));
    assert(d->arity==2 && d->slotcount<=16);
    double sum=0;
    uint64_t retired=0;
    unsigned entries=0;
    for(int i=-10;i<=10;i++) for(int j=-20;j<=5;j++) {
        Bender args[]={bender_wrap_number(j/10.0),bender_wrap_number(i/10.0)};
        BenderFiber *f=bender_fiber(targets[k],64,2,args); assert(f);
        bender_gcroot(bender_wrap_fiber(f));
        uint32_t saved=d->bytecode[heads[k]];
        assert(!(saved&0x80));
        d->bytecode[heads[k]]=saved|0x80;
        Bender ignored;
        assert(bender_continue(f,bender_wrap_nil(),&ignored)==BENDER_SIGNAL_DEBUG);
        d->bytecode[heads[k]]=saved;
        assert(pc_of(f)==heads[k] && bender_native_matches(d,generic[k]));
        Bender s[16];
        memcpy(s,slots(f),(size_t)d->slotcount*sizeof(Bender));
        for(int budget=0;budget<=2;budget++) {
            Bender answer=run_case(k,s,budget);
            assert(bender_checktype(answer,BENDER_NUMBER));
            if(!budget) {
                sum+=bender_unwrap_number(answer);
                retired+=last_retired;
                entries++;
            }
        }
        release(f);
    }
    assert(entries==546 && sum==14791);
    printf("canonical Mandelbrot: %u points x 3 budgets, exact sum=14791\n",entries);
    if(BACKEND_OBSERVE)
        printf("canonical Mandelbrot completed entries=%u retired=%" PRIu64 " ops/entry=%.3f\n",
               entries,retired,(double)retired/entries);
}
#endif
int main(int argc,char **argv) {
#ifdef NB_MANDEL
    assert(argc==3);
#else
    assert(argc==2);
#endif
    floating_environment(); char *source=read_source(argv[1]);
    bender_init(); poll_budget(0);
#ifdef NB_RAW
    nb_map_regions();
#endif
    BenderTable *env=bender_core_env(NULL); bender_gcroot(bender_wrap_table(env));
    assert(bender_dostring(env,source,"native-backend-source.ben",NULL)==BENDER_SIGNAL_OK);
    heap_root=bender_wrap_table(bender_table(1)); bender_gcroot(heap_root);
    bender_table_put(bender_unwrap_table(heap_root),bender_ckeywordv("alive"),bender_wrap_integer(73));
    for(int k=0;k<NB_CASES;k++) {
        if(k==9) continue; /* Canonical source uses its own real preheaders. */
        if(k<4) targets[k]=lookup(env,names[k]);
        else {
            const BenderNativeCode *c=generic[k]; BenderFuncDef *d=bender_funcdef_alloc();
            d->flags=c->flags; d->arity=c->arity; d->min_arity=c->min_arity; d->max_arity=c->max_arity;
            d->slotcount=c->slotcount; d->bytecode_length=c->length;
            d->bytecode=bender_malloc((size_t)c->length*sizeof(uint32_t));
            memcpy(d->bytecode,c->words,(size_t)c->length*sizeof(uint32_t));
            targets[k]=bender_thunk(d); bender_gcroot(bender_wrap_function(targets[k]));
        }
        assert(!targets[k]->def->native_code);
        assert(bender_native_matches(targets[k]->def,generic[k]));
        guards(k);
        Bender s[16];
        for(int budget=0;budget<=2;budget++) {
            const double ns[]={0,-0.0,1,3,6,4.5,-1};
            const double scales[]={0,-0.0,0.25,-0.5,DBL_MIN,0x1p-1074,DBL_MAX};
            for(size_t n=0;n<sizeof ns/sizeof *ns;n++)
                for(size_t t=0;t<sizeof scales/sizeof *scales;t++) {
                    seed(k,s,ns[n],scales[t]); run_case(k,s,budget);
                }
            if(k==3) {
                seed(k,s,5,-0.0); s[4]=bender_wrap_number(3); run_case(k,s,budget);
            }
            if(k>=6) {
                seed(k,s,3,k==8 ? 2 : DBL_MAX);
                s[2]=bender_wrap_number(k==7 ? -DBL_MAX : DBL_MAX);
                run_case(k,s,budget); /* destination aliases lhs; preserve on overflow */
            }
        }
        if(BACKEND_OBSERVE) for(int pc=heads[k];pc<=latches[k];pc++) assert(coverage[k][pc]>0);
        printf("%s exact region frontier/retirement/VM state passed\n",k<4?names[k]:"supplemental unit");
    }
    reentry_and_oracle();
    Bender extra[16];
    for(int budget=1;budget<=2;budget++) {
        seed(0,extra,6,0.25); autosuspend_case=1; run_case(0,extra,budget); autosuspend_case=0;
        seed(3,extra,5,-0.0); extra[4]=bender_wrap_number(3);
        frame_only_case=1; autosuspend_case=1; run_case(3,extra,budget);
        frame_only_case=0; autosuspend_case=0;
    }
#ifdef NB_MANDEL
    check_mandel(env,argv[2]);
#endif
    assert(status_seen[0] && status_seen[1]);
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
    assert(status_seen[2]);
#endif
    assert(bender_unwrap_integer(bender_table_get(bender_unwrap_table(heap_root),bender_ckeywordv("alive")))==73);
    for(int k=4;k<NB_CASES;k++) if(k!=9) bender_gcunroot(bender_wrap_function(targets[k]));
    bender_gcunroot(heap_root); bender_gcunroot(bender_wrap_table(env));
    free(source); bender_deinit();
#ifdef NB_RAW
    nb_unmap_regions();
    printf("raw ARM64 executable-memory differential passed: %llu cases\n",(unsigned long long)cases);
#endif
    printf("native backend correctness passed: %llu cases\n",(unsigned long long)cases);
    return 0;
}

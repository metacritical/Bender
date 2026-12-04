/* AI-authored offline ARM64 scan differential. No production dispatch. */
#include "state.h"
#include "fiber.h"
#include "bender-native-poll.h"
#include "native-backend-state.h"
#include <assert.h>
#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if !defined(BENDER_NANBOX_64) || defined(NDEBUG)
#error The scan probe requires NANBOX_64 and assertions
#endif

struct Scan { int pc, exit, step, receiver, index, pivot, element, test; };
#include NATIVE_SCAN_GLUE
#include "native-backend-map.h"
typedef uint32_t (*ScanLeaf)(const Bender *,uint32_t,double);
static ScanLeaf raw_leaves[NB_RAW_REGIONS], compact_leaves[NB_RAW_REGIONS];
typedef struct { int pc, credits; } Resume;
typedef struct { uint64_t batches, credits; } ScanWork;
enum { CAP=64 };

/* C control for precisely the call-free leaf ABI. Specialize direction and
 * comparison just as the bytecode emitter does. All finite NaN-box bit
 * patterns are numbers; real C type checks stay in the boxed reference. */
#define DEFINE_C_SCAN(name, step, cmp) \
static uint32_t name(const Bender *first,uint32_t extent,double pivot) { \
    uint32_t n=0; \
    for(;n<extent;n++) { \
        Bender x=first[(ptrdiff_t)n*(step)]; \
        if((x.u64&UINT64_C(0x7fffffffffffffff))>=UINT64_C(0x7ff0000000000000) || \
           !(x.number cmp pivot)) break; \
    } \
    return n; \
}
DEFINE_C_SCAN(c_ascending,1,<)
DEFINE_C_SCAN(c_descending,-1,>)
#undef DEFINE_C_SCAN
static ScanLeaf c_leaves[NB_RAW_REGIONS];

/* Establish a bounded affine range against the live owner count before
 * getting a backing address. No guard failure writes frame state or pays a
 * poll. The existing nonallocating room helper is the only reservation. */
static int reserve(const struct Scan *q,Bender *s,const BenderNativePollView *v) {
    if(!bender_checktype(s[q->receiver],BENDER_ARRAY) ||
       !bender_checkint(s[q->index]) || !bender_checktype(s[q->pivot],BENDER_NUMBER) ||
       !isfinite(bender_unwrap_number(s[q->pivot]))) return 0;
    int i=bender_unwrap_integer(s[q->index]);
    int len=bender_unwrap_array(s[q->receiver])->count;
    if(i<0 || i>=len) return 0;
    int cap=q->step>0?len-i:i+1;
    if(cap>CAP) cap=CAP;
    return bender_native_poll_room_visible(v,2*cap)?cap:0;
}

static Bender load(const struct Scan *q,const Bender *s,int i) {
    return bender_unwrap_array(s[q->receiver])->data[i];
}

static int comparable(Bender x) {
    return bender_checktype(x,BENDER_NUMBER) && isfinite(bender_unwrap_number(x));
}

static int taken(const struct Scan *q,Bender x,double pivot) {
    double n=bender_unwrap_number(x);
    return q->step>0?n<pivot:n>pivot; /* These are the actual QSort comparison words. */
}

static Resume batch(unsigned k,Bender *s,const BenderNativePollView *v,ScanLeaf leaf) {
    const struct Scan *q=&scans[k];
    Resume r={q->pc,0};
    int cap=reserve(q,s,v);
    if(!cap) return r;
    double pivot=bender_unwrap_number(s[q->pivot]);
    int ix=bender_unwrap_integer(s[q->index]);
    /* No raw address or element escapes the leaf, and obtaining the pointer
     * here is after the reservation. The owner remains in the boxed frame. */
    uint32_t count=leaf(bender_unwrap_array(s[q->receiver])->data+ix,(uint32_t)cap,pivot);
    assert(count<=(uint32_t)cap);
    ix+=(int)count*q->step;
    r.credits=2*(int)count;
    if(count) {
        s[q->index]=bender_wrap_integer(ix);
        s[q->element]=load(q,s,ix-q->step);
        s[q->test]=bender_wrap_true();
    }
    if(count<(uint32_t)cap) {
        Bender last=load(q,s,ix);
        s[q->element]=last;
        r.credits++;       /* CALL_1 retired; its following comparison may not. */
        if(comparable(last)) {
            assert(!taken(q,last,pivot));
            s[q->test]=bender_wrap_false();
            r.pc=q->exit;
        } else r.pc=q->pc+1;
    }
    bender_native_poll_consume_visible(v,r.credits);
    return r;
}

static Resume raw_batch(unsigned k,Bender *s,const BenderNativePollView *v) {
    return batch(k,s,v,raw_leaves[k]);
}

/* Independent boxed step oracle: pay each original debit separately. The
 * common reservation allows this path to prove that no poll is skipped. */
static Resume reference(unsigned k,Bender *s,const BenderNativePollView *v) {
    const struct Scan *q=&scans[k];
    Resume r={q->pc,0};
    int cap=reserve(q,s,v);
    for(int j=0;j<cap;j++) {
        int i=bender_unwrap_integer(s[q->index]);
        assert(!bender_native_poll(1)); r.credits++;
        Bender x=s[q->element]=load(q,s,i);
        if(!comparable(x)) { r.pc=q->pc+1; break; }
        int hit=taken(q,x,bender_unwrap_number(s[q->pivot]));
        s[q->test]=bender_wrap_boolean(hit);
        if(!hit) { r.pc=q->exit; break; }
        s[q->index]=bender_wrap_integer(i+q->step);
        assert(!bender_native_poll(1)); r.credits++;
    }
    return r;
}

static void set_budget(int n) {
    bender_vm.quantum=n!=0; bender_vm.quantum_remaining=n; bender_vm.quantum_inherit=n;
}

static void guards(unsigned k,Bender owner,const BenderNativePollView *v,ScanLeaf leaf) {
    const struct Scan *q=&scans[k];
    int n=bender_unwrap_array(owner)->count;
    int last=q->step>0?n-1:0;
    Bender initial[64],work[64];
    for(int i=0;i<64;i++) initial[i]=bender_wrap_nil();
    initial[q->receiver]=owner;
    initial[q->pivot]=bender_wrap_integer(0);
    initial[q->index]=q->step>0?bender_wrap_integer(last):bender_wrap_number(-0.0);
    struct { int slot; Bender bad; } invalid[]={
        {q->receiver,bender_wrap_nil()}, {q->index,bender_wrap_integer(-1)},
        {q->index,bender_wrap_integer(n)}, {q->index,bender_wrap_number(0.5)},
        {q->pivot,bender_wrap_number(INFINITY)}, {q->pivot,bender_wrap_number(NAN)},
    };
    for(size_t j=0;j<sizeof invalid/sizeof *invalid;j++) {
        Bender before[64];
        memcpy(work,initial,sizeof work);
        work[invalid[j].slot]=invalid[j].bad;
        memcpy(before,work,sizeof before);
        set_budget(300); Resume got=batch(k,work,v,leaf);
        assert(got.pc==q->pc && !got.credits && bender_vm.quantum_remaining==300);
        assert(!memcmp(before,work,sizeof work));
    }
    memcpy(work,initial,sizeof work);
    bender_interpreter_interrupt(NULL);
    set_budget(300); Resume got=batch(k,work,v,leaf);
    bender_interpreter_interrupt_handled(NULL);
    assert(got.pc==q->pc && !got.credits && bender_vm.quantum_remaining==300);
    assert(!memcmp(initial,work,sizeof work));
    bender_unwrap_array(owner)->data[last]=bender_wrap_integer(-q->step);
    got=batch(k,work,v,leaf);
    assert(got.pc==q->pc && got.credits==2 && bender_vm.quantum_remaining==298);
    assert(bender_unwrap_integer(work[q->index])==last+q->step);
    got=batch(k,work,v,leaf);
    assert(got.pc==q->pc && !got.credits && bender_vm.quantum_remaining==298);
}

static void checks(const BenderNativePollView *v) {
    BenderArray *a=bender_array(130);
    a->count=130;
    Bender owner=bender_wrap_array(a);
    bender_gcroot(owner);
    Bender values[]={bender_wrap_number(-0.0),bender_wrap_number(2),bender_wrap_nil(),
                     bender_wrap_true(),bender_wrap_number(INFINITY),bender_wrap_number(NAN),owner};
    const int budgets[]={0,1,2,3,8,127,128,129,300};
    unsigned cases=0,denied=0,mixed=0,exits=0;
    for(unsigned k=0;k<NB_RAW_REGIONS;k++) {
        const struct Scan *q=&scans[k];
        guards(k,owner,v,raw_leaves[k]);
        guards(k,owner,v,compact_leaves[k]);
        for(int miss=-1;miss<=65;miss++) for(size_t t=0;t<sizeof values/sizeof *values;t++) {
            for(int i=0;i<130;i++) a->data[i]=bender_wrap_integer(-q->step);
            int first=q->step>0?0:129;
            if(miss>=0) a->data[first+miss*q->step]=values[t];
            for(size_t n=0;n<sizeof budgets/sizeof *budgets;n++) {
                Bender s[64],ref[64];
                for(int i=0;i<64;i++) s[i]=bender_wrap_nil();
                s[q->receiver]=owner; s[q->pivot]=bender_wrap_integer(0);
                s[q->index]=q->step>0?bender_wrap_number(-0.0):bender_wrap_integer(first);
                s[q->element]=bender_wrap_integer(177); s[q->test]=bender_wrap_false();
                memcpy(ref,s,sizeof s);
                set_budget(budgets[n]); Resume want=reference(k,ref,v);
                int remaining=bender_vm.quantum_remaining;
                Bender c[64];
                memcpy(c,s,sizeof c);
                set_budget(budgets[n]); Resume got_c=batch(k,c,v,c_leaves[k]);
                assert(got_c.pc==want.pc && got_c.credits==want.credits);
                assert(remaining==bender_vm.quantum_remaining && !memcmp(ref,c,sizeof c));
                memcpy(c,s,sizeof c);
                set_budget(budgets[n]); Resume got_compact=batch(k,c,v,compact_leaves[k]);
                assert(got_compact.pc==want.pc && got_compact.credits==want.credits);
                assert(remaining==bender_vm.quantum_remaining && !memcmp(ref,c,sizeof c));
                set_budget(budgets[n]); Resume got=raw_batch(k,s,v);
                assert(got.pc==want.pc && got.credits==want.credits);
                assert(remaining==bender_vm.quantum_remaining && !memcmp(ref,s,sizeof s));
                cases++;
                denied+=!got.credits;
                mixed+=got.pc==q->pc+1;
                exits+=got.pc==q->exit;
            }
        }
    }
    assert(denied && mixed && exits);
    printf("read scan: %u exact state/credit cases, %u refusals, %u mixed exits, %u compare exits\n",
           cases,denied,mixed,exits);
    bender_gcunroot(owner);
}

static ScanWork qsort_call(BenderFunction *fn,Bender array,int length,const ScanLeaf *backend,
                           const BenderNativePollView *v) {
    BenderFuncDef *d=fn->def;
    Bender args[]={array,bender_wrap_integer(0),bender_wrap_integer(length-1)};
    BenderFiber *f=bender_fiber(fn,64,3,args);
    assert(f); bender_gcroot(bender_wrap_fiber(f));
    ScanWork work={0};
    for(;;) {
        for(unsigned i=0;i<NB_RAW_REGIONS;i++)
            if(backend) d->bytecode[scans[i].pc]|=0x80;
        Bender out;
        BenderSignal signal=bender_continue(f,bender_wrap_nil(),&out);
        for(unsigned i=0;i<NB_RAW_REGIONS;i++) d->bytecode[scans[i].pc]=qsort_words[scans[i].pc];
        if(signal==BENDER_SIGNAL_OK) { assert(out.u64==array.u64); break; }
        assert(backend && signal==BENDER_SIGNAL_DEBUG);
        BenderStackFrame *frame=bender_fiber_frame(f);
        assert(frame->func->def==d && f->stacktop==f->stackstart);
        unsigned k=0;
        while(k<NB_RAW_REGIONS && frame->pc!=d->bytecode+scans[k].pc) k++;
        assert(k<NB_RAW_REGIONS);
        Resume r;
        do {
            r=batch(k,f->data+f->frame,v,backend[k]);
            work.batches+=r.credits>0;
            work.credits+=(uint64_t)r.credits;
        } while(r.credits && r.pc==scans[k].pc);
        frame->pc=d->bytecode+r.pc;
    }
    bender_gcunroot(bender_wrap_fiber(f));
    return work;
}

static Bender input_cell(int k) {
    double v=((uint32_t)k*UINT32_C(2654435761)%503)-251.0;
    return bender_wrap_number(k%19?v:-0.0);
}

static uint64_t now_ns(void) {
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t)) abort();
    return UINT64_C(1000000000)*(uint64_t)t.tv_sec+(uint64_t)t.tv_nsec;
}

static void measure_sort(BenderFunction *fn,const ScanLeaf *backend,const char *arm,
                         const BenderNativePollView *v) {
    enum { CELLS=5000, CALLS=24, WARMUPS=2 };
    Bender oracle=bender_wrap_array(bender_array(CELLS)); bender_gcroot(oracle);
    Bender work=bender_wrap_array(bender_array(CELLS)); bender_gcroot(work);
    BenderArray *a=bender_unwrap_array(oracle), *b=bender_unwrap_array(work);
    a->count=b->count=CELLS;
    Bender seed[CELLS];
    for(int k=0;k<CELLS;k++) seed[k]=input_cell(k);
    memcpy(a->data,seed,sizeof seed);
    qsort_call(fn,oracle,CELLS,NULL,v);
    uint64_t vector=UINT64_C(14695981039346656037);
    for(int k=0;k<CELLS;k++) vector=(vector^a->data[k].u64)*UINT64_C(1099511628211);
    ScanWork expected={0};
    uint64_t elapsed=0;
    for(int n=0;n<WARMUPS+CALLS;n++) {
        memcpy(b->data,seed,sizeof seed);
        uint64_t start=now_ns();
        ScanWork got=qsort_call(fn,work,CELLS,backend,v);
        uint64_t ns=now_ns()-start;
        assert(!memcmp(a->data,b->data,sizeof seed));
        if(!n) expected=got;
        assert(got.batches==expected.batches && got.credits==expected.credits);
        if(n>=WARMUPS) elapsed+=ns;
    }
    assert(expected.batches);
    printf("{\"arm\":\"%s\",\"case\":\"qsort\",\"elapsed_ns\":%" PRIu64
           ",\"batches\":%" PRIu64 ",\"credits\":%" PRIu64 ",\"cells\":%d,"
           "\"warmups\":%d,\"calls\":%d,\"vector\":\"%016" PRIx64 "\"}\n",
           arm,elapsed,expected.batches,expected.credits,CELLS,WARMUPS,CALLS,vector);
    bender_gcunroot(work);
    bender_gcunroot(oracle);
}

static void measure_scan(const ScanLeaf *backend,const char *arm,const BenderNativePollView *v) {
    enum { CELLS=5000, CALLS=2048, WARMUPS=32 };
    unsigned k=0;
    while(k<NB_RAW_REGIONS && scans[k].step<0) k++;
    assert(k<NB_RAW_REGIONS);
    const struct Scan *q=&scans[k];
    BenderArray *a=bender_array(CELLS); a->count=CELLS;
    Bender owner=bender_wrap_array(a); bender_gcroot(owner);
    for(int j=0;j<CELLS;j++) a->data[j]=bender_wrap_integer(j==CELLS-1?1:-1);
    Bender slots[64];
    for(int j=0;j<64;j++) slots[j]=bender_wrap_nil();
    slots[q->receiver]=owner;
    slots[q->pivot]=bender_wrap_integer(0);
    ScanWork expected={0};
    uint64_t elapsed=0;
    for(int i=0;i<WARMUPS+CALLS;i++) {
        slots[q->index]=bender_wrap_integer(0);
        ScanWork got={0};
        Resume r;
        uint64_t start=now_ns();
        do {
            r=batch(k,slots,v,backend[k]);
            got.batches+=r.credits>0;
            got.credits+=(uint64_t)r.credits;
        } while(r.credits && r.pc==q->pc);
        uint64_t ns=now_ns()-start;
        assert(r.pc==q->exit && bender_unwrap_integer(slots[q->index])==CELLS-1);
        assert(slots[q->element].u64==bender_wrap_integer(1).u64);
        assert(slots[q->test].u64==bender_wrap_false().u64 && got.credits==2*CELLS-1);
        if(!i) expected=got;
        assert(got.batches==expected.batches && got.credits==expected.credits);
        if(i>=WARMUPS) elapsed+=ns;
    }
    printf("{\"arm\":\"%s\",\"case\":\"scan\",\"elapsed_ns\":%" PRIu64
           ",\"batches\":%" PRIu64 ",\"credits\":%" PRIu64 ",\"cells\":%d,"
           "\"warmups\":%d,\"calls\":%d}\n",
           arm,elapsed,expected.batches,expected.credits,CELLS,WARMUPS,CALLS);
    bender_gcunroot(owner);
}

static void check_sorts(BenderFunction *fn,const BenderNativePollView *v) {
    /* No source rewrite: compare every output cell of the vendored QSort. */
    const int lengths[]={0,1,2,17,130,5000};
    uint64_t batches=0;
    for(size_t i=0;i<sizeof lengths/sizeof *lengths;i++) {
        int n=lengths[i];
        BenderArray *a=bender_array(n);
        Bender raw=bender_wrap_array(a); bender_gcroot(raw);
        BenderArray *b=bender_array(n);
        Bender vm=bender_wrap_array(b); bender_gcroot(vm);
        a->count=b->count=n;
        for(int k=0;k<n;k++) a->data[k]=b->data[k]=input_cell(k);
        qsort_call(fn,vm,n,NULL,v);
        ScanWork c=qsort_call(fn,raw,n,c_leaves,v);
        if(n) assert(!memcmp(a->data,b->data,(size_t)n*sizeof(Bender)));
        for(int k=0;k<n;k++) a->data[k]=input_cell(k);
        ScanWork direct=qsort_call(fn,raw,n,raw_leaves,v);
        assert(c.batches==direct.batches && c.credits==direct.credits);
        batches+=direct.batches;
        if(n) assert(!memcmp(a->data,b->data,(size_t)n*sizeof(Bender)));
        for(int k=0;k<n;k++) a->data[k]=input_cell(k);
        ScanWork compact=qsort_call(fn,raw,n,compact_leaves,v);
        assert(c.batches==compact.batches && c.credits==compact.credits);
        if(n) assert(!memcmp(a->data,b->data,(size_t)n*sizeof(Bender)));
        bender_gcunroot(raw); bender_gcunroot(vm);
    }
    assert(batches>0);
    printf("canonical QSort: complete vectors match VM across %zu lengths; %" PRIu64 " raw batches\n",
           sizeof lengths/sizeof *lengths,batches);
}

int main(int argc,char **argv) {
    assert(argc==2 || argc==4);
    const char *arm=argc==4?argv[3]:NULL;
    int use_raw=!arm || !strcmp(arm,"raw") || !strcmp(arm,"compact");
    assert(use_raw || !strcmp(arm,"c"));
    _Static_assert(sizeof(Bender)==8 && FLT_EVAL_METHOD==0,"binary64 NaN-boxed ABI");
    uint64_t fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr)); assert(!fpcr);
    bender_init();
    BenderNativePollView v={0};
    assert(bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION,sizeof v,&v));
    if(use_raw) nb_map_regions();
    for(unsigned i=0;i<NB_RAW_REGIONS;i++) {
        _Static_assert(sizeof raw_leaves[0]==sizeof nb_raw_functions[0][0],"ARM64 code pointer size");
        if(use_raw) {
            memcpy(&raw_leaves[i],&nb_raw_functions[0][i],sizeof raw_leaves[i]);
            memcpy(&compact_leaves[i],&nb_raw_functions[1][i],sizeof compact_leaves[i]);
        }
        c_leaves[i]=scans[i].step>0?c_ascending:c_descending;
    }
    if(!arm) checks(&v);
    set_budget(0);
    BenderTable *env=bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    FILE *fp=fopen(argv[1],"rb"); assert(fp);
    char source[4096];
    size_t len=fread(source,1,sizeof source-1,fp);
    assert(feof(fp) && len>0 && !ferror(fp)); fclose(fp); source[len]=0;
    assert(bender_dostring(env,source,argv[1],NULL)==BENDER_SIGNAL_OK);
    Bender target;
    assert(bender_resolve(env,bender_csymbol("qsort!"),&target));
    BenderFunction *fn=bender_unwrap_function(target);
    BenderFuncDef *d=fn->def;
    assert(d->arity==3 && d->bytecode_length==sizeof qsort_words/sizeof qsort_words[0]);
    assert(!d->native_code && !memcmp(d->bytecode,qsort_words,sizeof qsort_words));
    if(arm) {
        const ScanLeaf *backend=!use_raw?c_leaves:!strcmp(arm,"raw")?raw_leaves:compact_leaves;
        if(!strcmp(argv[2],"qsort")) measure_sort(fn,backend,arm,&v);
        else {
            assert(!strcmp(argv[2],"scan"));
            measure_scan(backend,arm,&v);
        }
    } else check_sorts(fn,&v);
    if(use_raw) nb_unmap_regions();
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
}

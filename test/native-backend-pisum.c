/* AI-authored exact-state probe over all 500 executions of the original
 * inner loop. The surrounding loop, mutable array store and return run in
 * the ordinary interpreter; the production C strip is a separate oracle.
 */
#include "state.h"
#include "fiber.h"
#include "bender-native-poll.h"
#include "native-backend-state.h"
#include <assert.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef NDEBUG
#error exact-state probe requires assertions
#endif
#include NATIVE_BACKEND_GLUE
#include "native-backend-map.h"

#ifdef NB_CLOBBER_POLL
extern int nb_clobber_poll(int);
#define PI_RAW_POLL nb_clobber_poll
#else
#define PI_RAW_POLL bender_native_poll
#endif

static uint64_t bits(Bender b) {
    assert(bender_checktype(b,BENDER_NUMBER));
    double x=bender_unwrap_number(b);
    uint64_t word;
    memcpy(&word,&x,sizeof word);
    return word;
}

static void set_budget(int n) {
    bender_vm.quantum=n!=0;
    bender_vm.quantum_remaining=n;
    bender_vm.quantum_inherit=n;
}

#if PI_OBSERVE
static void cmp_slots(const Bender *a,const Bender *b) {
    for(int s=0;s<PI_SLOTS;s++) {
        assert(bender_type(a[s])==bender_type(b[s]));
        if(bender_checktype(a[s],BENDER_NUMBER)) assert(bits(a[s])==bits(b[s]));
        else assert(bender_equals(a[s],b[s]));
    }
}

static uint64_t compare_region(Bender *s,BenderFuncDef *d,int variant,int budget) {
    BenderNativeBackendState raw,obs={0};
    Bender expected[PI_SLOTS];
    memcpy(expected,s,sizeof expected);
    assert(prepare(s,&raw));
    set_budget(budget);
    c_strip(expected,d,&obs);
    int remaining=bender_vm.quantum_remaining;
    set_budget(budget);
    nb_raw_functions[variant][0](&raw,PI_RAW_POLL);
    assert(bender_vm.quantum_remaining==remaining);
    set_budget(0);
    assert(raw.resume==obs.resume && raw.status==obs.status);
    if(budget) {
        assert(raw.resume==PI_LATCH && raw.status==BENDER_NATIVE_BACKEND_INTERRUPT);
        assert(remaining==0);
    } else {
        assert(raw.resume==PI_LATCH+1 && raw.status==BENDER_NATIVE_BACKEND_EXIT);
    }
    assert(raw.ticks==obs.ticks && raw.edges==obs.edges);
    assert(!memcmp(raw.retired,obs.retired,sizeof obs.retired));
    flush(s,&raw);
    cmp_slots(s,expected);
    uint64_t retired=0;
    for(int pc=0;pc<64;pc++) retired+=raw.retired[pc];
    assert(retired+(budget!=0)==raw.ticks);
    return retired;
}
#endif

static BenderFiber *new_fiber(BenderFunction *fn) {
    BenderFiber *f=bender_fiber(fn,64,0,NULL);
    assert(f);
    bender_gcroot(bender_wrap_fiber(f));
    return f;
}

static BenderSignal next_header(BenderFiber *f,BenderFuncDef *d,Bender *out) {
    assert(!memcmp(d->bytecode,pi_words,sizeof pi_words));
    d->bytecode[PI_HEADER]|=0x80;
    BenderSignal signal=bender_continue(f,bender_wrap_nil(),out);
    d->bytecode[PI_HEADER]=pi_words[PI_HEADER];
    return signal;
}

#if PI_OBSERVE
static void refuse(const Bender *s) {
    Bender bad[PI_SLOTS],before[PI_SLOTS];
    BenderNativeBackendState state,sentinel;
    Bender bad_values[]={bender_wrap_nil(),bender_wrap_number(NAN),bender_wrap_number(-0.0),
                         bender_wrap_number(1.5),bender_wrap_number(1048577)};
    memset(&sentinel,0xa5,sizeof sentinel);
    for(size_t i=0;i<sizeof bad_values/sizeof bad_values[0];i++) {
        memcpy(bad,s,sizeof bad);
        bad[PI_COUNTER]=bad_values[i];
        memcpy(before,bad,sizeof bad);
        memcpy(&state,&sentinel,sizeof state);
        assert(!prepare(bad,&state));
        assert(!memcmp(before,bad,sizeof bad) && !memcmp(&state,&sentinel,sizeof state));
    }
}

static void resume_interrupt(BenderFunction *fn,BenderArray *output,uint64_t expect,int variant) {
    BenderFuncDef *d=fn->def;
    BenderFiber *f=new_fiber(fn);
    Bender answer;
    assert(next_header(f,d,&answer)==BENDER_SIGNAL_DEBUG);
    BenderStackFrame *frame=bender_fiber_frame(f);
    assert(frame->pc==d->bytecode+PI_HEADER);
    refuse(f->data+f->frame);
    compare_region(f->data+f->frame,d,variant,1);
    frame->pc=d->bytecode+PI_LATCH;
    bender_collect();
    assert(bender_continue(f,bender_wrap_nil(),&answer)==BENDER_SIGNAL_OK);
    assert(bits(answer)==expect && bits(output->data[0])==expect);
    bender_gcunroot(bender_wrap_fiber(f));
}

static void whole_function(BenderFunction *fn,BenderArray *output,uint64_t expect,int variant) {
    BenderFuncDef *d=fn->def;
    output->data[0]=bender_wrap_number(-1);
    BenderFiber *f=new_fiber(fn);
    Bender answer;
    unsigned entries=0;
    uint64_t retired=0;
    BenderSignal signal;
    while((signal=next_header(f,d,&answer))==BENDER_SIGNAL_DEBUG) {
        BenderStackFrame *frame=bender_fiber_frame(f);
        assert(frame->pc==d->bytecode+PI_HEADER && frame->func==fn);
        Bender *s=f->data+f->frame;
        if(!entries) {
            for(int budget=1;budget<=2;budget++) {
                Bender probe[PI_SLOTS];
                memcpy(probe,s,sizeof probe);
                compare_region(probe,d,variant,budget);
            }
        } else assert(bits(output->data[0])==expect);
        retired+=compare_region(s,d,variant,0);
        frame->pc=d->bytecode+PI_LATCH+1;
        entries++;
    }
    assert(signal==BENDER_SIGNAL_OK && entries==500);
    assert(bits(answer)==expect && bits(output->data[0])==expect);
    bender_gcunroot(bender_wrap_fiber(f));
    printf("canonical pisum %s: bits=%016" PRIx64 " entries=%u retired=%" PRIu64 " ops/entry=%.3f\n",
           variant?"carry":"raw",expect,entries,retired,(double)retired/entries);
}
#else
static uint64_t now_ns(void) {
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t)) abort();
    return UINT64_C(1000000000)*(uint64_t)t.tv_sec+(uint64_t)t.tv_nsec;
}

/* Both arms use the original interpreter for the whole outer loop. The
 * sentinel establishes that every one of its stores actually ran, including
 * the last, without simplifying or changing any original source operation. */
static void measure_call(BenderFunction *fn,BenderArray *output,uint64_t expect,int variant) {
    BenderFuncDef *d=fn->def;
    const Bender reset=bender_wrap_number(-1);
    output->data[0]=reset;
    BenderFiber *f=new_fiber(fn);
    Bender answer;
    unsigned entries=0;
    BenderSignal signal;
    while((signal=next_header(f,d,&answer))==BENDER_SIGNAL_DEBUG) {
        BenderStackFrame *frame=bender_fiber_frame(f);
        assert(frame->pc==d->bytecode+PI_HEADER && frame->func==fn);
        if(entries) assert(bits(output->data[0])==expect);
        output->data[0]=reset;
        Bender *s=f->data+f->frame;
        BenderNativeBackendState st;
        if(variant<0) c_strip(s,d,&st); /* Production strip owns its own boundary. */
        else {
            assert(prepare(s,&st));
            nb_raw_functions[variant][0](&st,PI_RAW_POLL);
            flush(s,&st);
        }
        assert(st.resume==PI_LATCH+1 && st.status==BENDER_NATIVE_BACKEND_EXIT);
        frame->pc=d->bytecode+st.resume;
        entries++;
    }
    assert(signal==BENDER_SIGNAL_OK && entries==500);
    assert(bits(answer)==expect && bits(output->data[0])==expect);
    bender_gcunroot(bender_wrap_fiber(f));
}

static void measure(BenderFunction *fn,BenderArray *output,uint64_t expect,const char *arm) {
    int variant=!strcmp(arm,"c")?-1:!strcmp(arm,"raw")?0:!strcmp(arm,"carry")?1:-2;
    assert(variant>=-1);
    uint64_t map_ns=0;
    if(variant>=0) {
        uint64_t start=now_ns();
        nb_map_regions();
        map_ns=now_ns()-start; /* Both raw variants map together; not an emission time. */
    }
    measure_call(fn,output,expect,variant);
    enum { CALLS=3 };
    uint64_t start=now_ns();
    for(int i=0;i<CALLS;i++) measure_call(fn,output,expect,variant);
    uint64_t elapsed=now_ns()-start;
    if(variant>=0) nb_unmap_regions();
    printf("{\"arm\":\"%s\",\"elapsed_ns\":%" PRIu64 ",\"map_ns\":%" PRIu64
           ",\"warmup_calls\":1,\"timed_calls\":%d,\"entries_per_call\":500,"
           "\"array_stores_per_call\":500,\"result_bits\":\"%016" PRIx64 "\"}\n",
           arm,elapsed,map_ns,CALLS,expect);
}
#endif

int main(int argc,char **argv) {
#if PI_OBSERVE
    assert(argc==2);
#else
    assert(argc==3);
#endif
    uint64_t fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    assert(!fpcr);
    bender_init(); set_budget(0);
    BenderTable *env=bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    FILE *fp=fopen(argv[1],"rb"); assert(fp);
    char source[2048];
    size_t n=fread(source,1,sizeof source-1,fp);
    assert(feof(fp) && n>0 && !ferror(fp)); fclose(fp);
    source[n]=0;
    assert(bender_dostring(env,source,argv[1],NULL)==BENDER_SIGNAL_OK);
    Bender fun,arr,answer;
    assert(bender_resolve(env,bender_csymbol("pisum"),&fun));
    assert(bender_resolve(env,bender_csymbol("pisum-vol"),&arr));
    BenderFunction *fn=bender_unwrap_function(fun);
    BenderArray *output=bender_unwrap_array(arr);
    BenderFuncDef *d=fn->def;
    assert(output->count==1);
    assert(!d->native_code && d->arity==0 && d->slotcount==PI_SLOTS);
    assert(d->bytecode_length==sizeof pi_words/sizeof pi_words[0]);
    assert(!memcmp(d->bytecode,pi_words,sizeof pi_words));
    BenderFiber *oracle=new_fiber(fn);
    assert(bender_continue(oracle,bender_wrap_nil(),&answer)==BENDER_SIGNAL_OK);
    uint64_t expected=bits(answer);
    assert(bits(output->data[0])==expected);
    bender_gcunroot(bender_wrap_fiber(oracle));
#if PI_OBSERVE
    nb_map_regions();
    for(int variant=0;variant<NB_RAW_VARIANTS;variant++) {
        whole_function(fn,output,expected,variant);
        resume_interrupt(fn,output,expected,variant);
    }
    nb_unmap_regions();
#else
    measure(fn,output,expected,argv[2]);
#endif
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
    return 0;
}

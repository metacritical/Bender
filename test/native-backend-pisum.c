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

int main(int argc,char **argv) {
    assert(argc==2);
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
    nb_map_regions();
    for(int variant=0;variant<NB_RAW_VARIANTS;variant++) {
        whole_function(fn,output,expected,variant);
        resume_interrupt(fn,output,expected,variant);
    }
    nb_unmap_regions();
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
    return 0;
}

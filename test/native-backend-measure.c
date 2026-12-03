/* AI-authored, user-directed offline backend study driver.
 * ROI = header-seed copy + common guards/unbox/full 1816-byte state init + one
 * whole-loop region call + actual dirty boxing/flush + full-frame semantic hash.
 * NOT source-call/VM end-to-end time: source loading, preheader execution, VM
 * postlude, allocation, validation, and the declared preflight are outside ROI.
 * All regions use identical instrumentation=0.
 */
#include "state.h"
#include "fiber.h"
#include "native-backend-state.h"
#include <assert.h>
#include <errno.h>
#include <fenv.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef NDEBUG
#error measurement validation requires assertions
#endif
#if defined(__FAST_MATH__) || FLT_EVAL_METHOD != 0
#error measurement requires strict binary64
#endif
#pragma STDC FP_CONTRACT OFF
#include NATIVE_BACKEND_GLUE
#ifdef NB_RAW
#include "native-backend-map.h"
#endif
#if BACKEND_OBSERVE
#error measurement must use uniformly uninstrumented generated regions
#endif

static const char *case_names[]={"branch-weighted","branch-extra","branch-copy","branch-root"};
static const char *backend_names[]={"c","llvm","arm",
#ifdef NB_RAW
    "raw","carry"
#endif
};
static void call_region(int k,int backend,BenderNativeBackendState *s) {
#ifdef NB_RAW
    if(backend>=3) { nb_raw_functions[backend-3][k](s,bender_native_poll); return; }
#endif
    regions[k][backend](s);
}
static Bender *slots(BenderFiber *f) { return f->data+f->frame; }
static uint64_t bits(double x) { uint64_t u; memcpy(&u,&x,sizeof u); return u; }
static uint64_t mix(uint64_t h,uint64_t word) {
    for(int i=0;i<8;i++) { h^=(word>>(8*i))&255; h*=UINT64_C(1099511628211); }
    return h;
}
static uint64_t frame_hash(const Bender *s,int count) {
    uint64_t h=UINT64_C(14695981039346656037);
    for(int i=0;i<count;i++) {
        BenderType t=bender_type(s[i]); h=mix(h,(uint64_t)t);
        if(t==BENDER_NUMBER) h=mix(h,bits(bender_unwrap_number(s[i])));
        else if(t==BENDER_BOOLEAN) h=mix(h,(uint64_t)bender_truthy(s[i]));
        /* Nil and opaque roots contribute their type, NEVER an address. Source
         * positive-N cases overwrite selected carry; unknown scratch remains. */
    }
    return h;
}
static uint64_t monotonic_ns(void) {
    struct timespec ts; if(clock_gettime(CLOCK_MONOTONIC,&ts)) abort();
    return (uint64_t)ts.tv_sec*UINT64_C(1000000000)+(uint64_t)ts.tv_nsec;
}
static uint64_t fp_environment(void) {
    assert(fegetround()==FE_TONEAREST); uint64_t fpcr=0;
#if defined(__aarch64__) || defined(__arm64__)
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    assert(!(fpcr&((UINT64_C(3)<<22)|(UINT64_C(1)<<24)|(UINT64_C(1)<<25)|
                  (UINT64_C(31)<<8)|(UINT64_C(1)<<15))));
#endif
    return fpcr;
}
static char *read_source(const char *path) {
    FILE *fp=fopen(path,"rb"); assert(fp); assert(!fseek(fp,0,SEEK_END));
    long n=ftell(fp); assert(n>=0); rewind(fp); char *s=malloc((size_t)n+1); assert(s);
    assert(fread(s,1,(size_t)n,fp)==(size_t)n); fclose(fp); s[n]=0; return s;
}
static BenderFunction *lookup(BenderTable *env,const char *name) {
    Bender v; assert(bender_resolve(env,bender_csymbol(name),&v));
    assert(bender_checktype(v,BENDER_FUNCTION)); return bender_unwrap_function(v);
}
static BenderFiber *spawn(BenderFunction *fn,const Bender *args) {
    BenderFiber *f=bender_fiber(fn,64,fn->def->arity,args); assert(f);
    bender_gcroot(bender_wrap_fiber(f)); return f;
}
static void release(BenderFiber *f) { bender_gcunroot(bender_wrap_fiber(f)); }
static uint64_t number_result(BenderFiber *f) {
    Bender out; assert(bender_continue(f,bender_wrap_nil(),&out)==BENDER_SIGNAL_OK);
    assert(bender_checktype(out,BENDER_NUMBER)); return bits(bender_unwrap_number(out));
}
static long integer_arg(const char *s,long low,long high) {
    char *end; errno=0; long n=strtol(s,&end,10);
    assert(!errno && *s && !*end && n>=low && n<=high); return n;
}
static int named_arg(const char *s,const char *const *names,int count) {
    for(int i=0;i<count;i++) if(!strcmp(s,names[i])) return i;
    assert(!"unknown case/backend"); return -1;
}
static void no_counters(const BenderNativeBackendState *st) {
    assert(st->ticks==0 && st->edges==0);
    for(int i=0;i<64;i++) assert(st->retired[i]==0);
}
int main(int argc,char **argv) {
    /* CASE BACKEND N SCALE REPS SOURCE. Study protocol freezes these externally;
     * there is no automatic calibration, repetition tuning, or trial scheduler. */
    assert(argc==7);
    int k=named_arg(argv[1],case_names,4);
    int backend=named_arg(argv[2],backend_names,sizeof backend_names/sizeof backend_names[0]);
    long n=integer_arg(argv[3],1,1000000), reps=integer_arg(argv[5],1,1000000);
    char *end; errno=0; double scale=strtod(argv[4],&end);
    assert(!errno && *argv[4] && !*end && isfinite(scale));
    uint64_t fpcr=fp_environment(); char *source=read_source(argv[6]);
    bender_init(); bender_vm.quantum=0; bender_vm.quantum_remaining=0; bender_vm.quantum_inherit=0;
#ifdef NB_RAW
    if(backend>=3) nb_map_regions();
#endif
    BenderTable *env=bender_core_env(NULL); bender_gcroot(bender_wrap_table(env));
    /* The original fixture's banner remains in raw stdout before JSON. */
    assert(bender_dostring(env,source,"native-backend-measure-source.ben",NULL)==BENDER_SIGNAL_OK);
    BenderFunction *targets[4];
    for(int i=0;i<4;i++) {
        targets[i]=lookup(env,case_names[i]); assert(!targets[i]->def->native_code);
        assert(bender_native_matches(targets[i]->def,generic[i]));
    }
    BenderFunction *fn=targets[k]; BenderFuncDef *d=fn->def;
    assert(d->slotcount>0 && d->slotcount<=64);
    Bender root=bender_wrap_table(bender_table(1)); bender_gcroot(root);
    Bender args[3]={bender_wrap_number((double)n),bender_wrap_number(scale),bender_wrap_number(2)};
    if(k==3) args[2]=root;
    BenderFiber *oracle=spawn(fn,args);
    uint64_t result_bits=number_result(oracle); release(oracle);
    /* Capture the ACTUAL original-source preheader effects, rather than using
     * role maps or reconstructing those bytecode instructions in this driver. */
    BenderFiber *capture=spawn(fn,args);
    uint32_t original=d->bytecode[heads[k]]; d->bytecode[heads[k]]=original|0x80;
    Bender ignored; assert(bender_continue(capture,bender_wrap_nil(),&ignored)==BENDER_SIGNAL_DEBUG);
    assert(bender_fiber_frame(capture)->pc==d->bytecode+heads[k]);
    d->bytecode[heads[k]]=original;
    assert(bender_native_matches(d,generic[k]));
    Bender seed[64],reference[64],work[64];
    for(int i=0;i<64;i++) seed[i]=bender_wrap_nil();
    memcpy(seed,slots(capture),(size_t)d->slotcount*sizeof(Bender));
    memcpy(reference,seed,sizeof seed);
    BenderNativeBackendState observation={0}; references[k](reference,&observation);
    no_counters(&observation); assert(observation.status==BENDER_NATIVE_BACKEND_EXIT);
    uint64_t expected_frame_hash=frame_hash(reference,d->slotcount);
    /* Exactly one selected-backend preflight is declared per child, outside ROI.
     * Validate its full frontier hash against existing inline C, then continue
     * the original VM from its outgoing PC and compare actual source output. */
    BenderNativeBackendState state;
    memcpy(work,seed,sizeof seed); assert(prepare(k,work,&state));
    call_region(k,backend,&state); no_counters(&state);
    assert(state.status==0 && state.resume==observation.resume);
    flush(k,work,&state); assert(frame_hash(work,d->slotcount)==expected_frame_hash);
    BenderFiber *preflight=spawn(fn,args);
    memcpy(slots(preflight),work,(size_t)d->slotcount*sizeof(Bender));
    bender_fiber_frame(preflight)->pc=d->bytecode+state.resume;
    assert(number_result(preflight)==result_bits); release(preflight);
    /* Keep capture rooted through the ROI: any untouched boxed heap slots in
     * seed/work remain represented by a real GC-visible original-source frame. */
    uint64_t source_hash=UINT64_C(14695981039346656037);
    for(int pc=0;pc<d->bytecode_length;pc++) source_hash=mix(source_hash,d->bytecode[pc]);
    const char *preflight_env=getenv("BENDER_BACKEND_PREFLIGHT_ONLY");
    int preflight_only=preflight_env && !strcmp(preflight_env,"1");
    uint64_t expected_checksum=UINT64_C(14695981039346656037);
    for(long r=0;r<reps;r++) expected_checksum=mix(expected_checksum,expected_frame_hash);
    uint64_t checksum=expected_checksum;
    char elapsed_field[80]="\"elapsed_ns\":null,";
    if(!preflight_only) {
        checksum=UINT64_C(14695981039346656037);
        uint64_t start=monotonic_ns();
        for(long r=0;r<reps;r++) {
            memcpy(work,seed,sizeof seed); /* 64 boxed slots, identical for every arm. */
            if(!prepare(k,work,&state)) abort(); /* Includes the complete state zero. */
            call_region(k,backend,&state); /* One call for the entire region. */
            flush(k,work,&state); /* Every actually dirty selected slot, actual tag. */
            checksum=mix(checksum,frame_hash(work,d->slotcount));
        }
        uint64_t elapsed=monotonic_ns()-start;
        snprintf(elapsed_field,sizeof elapsed_field,"\"elapsed_ns\":%" PRIu64 ",",elapsed);
    }
    /* Preflight-only reaches neither clock call nor the repeated region loop;
     * its checksum is the oracle's expected fold for the requested repetitions. */
    no_counters(&state); assert(state.status==0 && state.resume==observation.resume);
    assert(checksum==expected_checksum); assert(frame_hash(work,d->slotcount)==expected_frame_hash);
    assert(fp_environment()==fpcr);
    printf("{\"study\":\"offline-native-backend\",\"roi\":\"region+common-boundary+full-frame-hash\","
           "\"case\":\"%s\",\"backend\":\"%s\",\"n\":%ld,\"scale_bits\":\"%016" PRIx64 "\","
           "\"repetitions\":%ld,%s\"preflight_only\":%s,\"checksum_bits\":\"%016" PRIx64 "\","
           "\"frontier_hash\":\"%016" PRIx64 "\",\"result_bits\":\"%016" PRIx64 "\","
           "\"source_words_hash\":\"%016" PRIx64 "\",\"slotcount\":%d,\"header\":%d,"
           "\"resume\":%u,\"state_bytes\":%zu,\"instrumented\":false,\"fpcr\":\"%016" PRIx64 "\","
           "\"preflight_calls\":1,\"source_vm_oracle\":true}\n",
           case_names[k],backend_names[backend],n,bits(scale),reps,elapsed_field,
           preflight_only?"true":"false",checksum,
           expected_frame_hash,result_bits,source_hash,d->slotcount,heads[k],state.resume,sizeof state,fpcr);
    release(capture); bender_gcunroot(root); bender_gcunroot(bender_wrap_table(env));
    free(source); bender_deinit();
#ifdef NB_RAW
    if(backend>=3) nb_unmap_regions();
#endif
    return 0;
}

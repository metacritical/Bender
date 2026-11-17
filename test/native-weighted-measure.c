/* AI-authored fixed-protocol microbenchmark. Correctness harness runs first.
 * One executable, two descriptors of identical bytecode; no timing tuning. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 0
#endif
#if BENDER_NATIVE_TELEMETRY
static uint64_t resident_region_hits;
#define BENDER_NATIVE_NUMERIC_LOOP_HOOK(PC) (++resident_region_hits)
#endif
#include WEIGHTED_PRELUDE_C
#include WEIGHTED_CONTROL_C
#include WEIGHTED_RESIDENT_C

static uint64_t monotonic_ns(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) abort();
    return (uint64_t) ts.tv_sec * UINT64_C(1000000000) + (uint64_t)ts.tv_nsec;
}
static BenderFunction *from_descriptor(const BenderNativeCode *c) {
    BenderFuncDef *d = bender_funcdef_alloc();
    d->flags=c->flags; d->slotcount=c->slotcount; d->arity=c->arity;
    d->min_arity=c->min_arity; d->max_arity=c->max_arity;
    d->bytecode_length=c->length;
    d->bytecode=bender_malloc((size_t)c->length*sizeof(uint32_t));
    memcpy(d->bytecode,c->words,(size_t)c->length*sizeof(uint32_t));
    assert(!c->constants_length);
    BenderFunction *fn=bender_thunk(d);
    bender_gcroot(bender_wrap_function(fn));
    if (!bender_native_register(fn,c)) abort();
    return fn;
}
int main(int argc, char **argv) {
    assert(argc==2);
    int resident=!strcmp(argv[1],"resident");
    assert(resident || !strcmp(argv[1],"control"));
    if (nx_910_code.length != nx_911_code.length ||
        nx_910_code.slotcount != nx_911_code.slotcount ||
        nx_910_code.flags != nx_911_code.flags ||
        nx_910_code.arity != nx_911_code.arity ||
        memcmp(nx_910_code.words,nx_911_code.words,
               (size_t)nx_910_code.length*sizeof(uint32_t))) abort();
    const BenderNativeCode *code=resident ? &nx_911_code : &nx_910_code;
    bender_init(); bender_vm.quantum=0;
    BenderFunction *fn=from_descriptor(code);
    const int n=1000000, repetitions=100;
    Bender args[2]={bender_wrap_number(n),bender_wrap_number(0.25)};
    BenderFiber *f=bender_fiber(fn,64,2,args);
    bender_gcroot(bender_wrap_fiber(f));
    double checksum=0;
    uint64_t start=monotonic_ns();
    for(int r=0;r<repetitions;r++) {
        if(r) bender_fiber_reset(f,fn,2,args);
        Bender result;
        BenderSignal signal = bender_continue(f,bender_wrap_nil(),&result);
        if (signal != BENDER_SIGNAL_OK) abort();
        if (!bender_checktype(result,BENDER_NUMBER)) abort();
        checksum+=bender_unwrap_number(result);
    }
    uint64_t elapsed=monotonic_ns()-start, bits;
    double want=(double)repetitions*0.25*(double)n*(double)(n-1)/2.0;
    if (checksum != want) abort(); memcpy(&bits,&checksum,sizeof(bits));
#if BENDER_NATIVE_TELEMETRY
    if (!(resident ? nx_911_entries>0 : nx_910_entries>0)) abort();
    if (resident_region_hits != (resident ? repetitions : 0)) abort();
    if ((resident ? nx_911_fallbacks : nx_910_fallbacks) != 0) abort();
    if ((resident ? nx_911_edges : nx_910_edges) != (uint64_t)n*repetitions) abort();
    uint64_t entries=resident ? nx_911_entries : nx_910_entries;
    uint64_t edges=resident ? nx_911_edges : nx_910_edges;
#else
    uint64_t entries=0,edges=0;
#endif
    printf("{\"mode\":\"%s\",\"n\":%d,\"repetitions\":%d,\"elapsed_ns\":%" PRIu64
           ",\"checksum_bits\":\"%016" PRIx64 "\",\"entries\":%" PRIu64 ",\"edges\":%" PRIu64 "}\n",
           argv[1],n,repetitions,elapsed,bits,entries,edges);
    bender_gcunroot(bender_wrap_fiber(f));
    bender_gcunroot(bender_wrap_function(fn)); bender_deinit();
    return 0;
}

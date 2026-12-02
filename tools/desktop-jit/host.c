/* AI-authored, closed single-owner desktop host. One process, one live
 * rooted target, one synchronous compiler rendezvous, no global publication. */
#include <bender.h>
#include "desktop-unit.h"
#include "native_registry_internal.h"
#include <dlfcn.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <limits.h>

static double now_ms(void) { return clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW)*1e-6; }
static int fail(const char *s) { fprintf(stderr,"bender-jit: %s\n",s); return 2; }
typedef struct { double emit_ms, load_ms, validate_ms; } Timings;

static int apply(BenderTable *env, BenderFunction *fn, int n, Bender *args, Bender *out) {
    BenderFiber *f=bender_fiber(fn,64,n,args);
    if (!f) return 0;
    Bender root=bender_wrap_fiber(f);
    bender_gcroot(root);
    f->env=env;
    int ok=bender_loop_fiber(f)==BENDER_STATUS_DEAD;
    *out=f->last_value;
    if (!ok) bender_stacktrace_ext(f,*out,"");
    bender_gcunroot(root);
    return ok;
}

static int unclaimed(BenderFunction *f) {
    BenderNativeRegistrySnapshot s=bender_native_registry_snapshot(f->def);
    return !f->def->native_code && !s.unique && !s.poisoned && !s.ambiguous;
}

/* Independent of surface syntax. Before even the interpreted first call,
 * exclude calls, allocation, nonlocal mutations and captures. A bounded
 * reduction has one backward unconditional edge; the surface validator
 * independently establishes the loop's immutable parameters and induction. */
static int scalar_only(BenderFuncDef *d) {
    int backward=0;
    if (d->defs_length || d->environments_length || d->min_arity!=d->arity || d->max_arity!=d->arity ||
        d->bytecode_length<=0 || d->bytecode_length>128 || d->slotcount>32 ||
        d->constants_length<0 || d->constants_length>128) return 0;
    for (int i=0;i<d->constants_length;i++)
        if (!bender_checktype(d->constants[i],BENDER_NUMBER) && !bender_checktype(d->constants[i],BENDER_BOOLEAN)) return 0;
    for (int i=0;i<d->bytecode_length;i++) {
        uint32_t w=d->bytecode[i];
        switch (w&255) {
            case JOP_JUMP:
                if (((int32_t)w>>8)==0) return 0;
                if (((int32_t)w>>8)<0 && (++backward>1 || d->arity!=3)) return 0;
                break;
            case JOP_JUMP_IF: case JOP_JUMP_IF_NOT: if ((int32_t)w>>16 <= 0) return 0; break;
            case JOP_ADD: case JOP_ADD_NUM: case JOP_ADD_IMMEDIATE:
            case JOP_SUBTRACT: case JOP_SUBTRACT_NUM: case JOP_SUBTRACT_IMMEDIATE:
            case JOP_MULTIPLY: case JOP_MULTIPLY_NUM: case JOP_MULTIPLY_IMMEDIATE:
            case JOP_DIVIDE: case JOP_DIVIDE_NUM: case JOP_DIVIDE_IMMEDIATE:
            case JOP_LESS_THAN: case JOP_LESS_THAN_IMMEDIATE: case JOP_LESS_THAN_EQUAL:
            case JOP_GREATER_THAN: case JOP_GREATER_THAN_IMMEDIATE: case JOP_GREATER_THAN_EQUAL:
            case JOP_EQUALS: case JOP_EQUALS_IMMEDIATE: case JOP_RETURN:
            case JOP_LOAD_TRUE: case JOP_LOAD_FALSE: case JOP_LOAD_CONSTANT:
            case JOP_LOAD_INTEGER: case JOP_MOVE_NEAR: case JOP_MOVE_FAR: break;
            default: return 0;
        }
    }
    return backward ? 2 : 1;
}

/* Between completed calls only. No worker sees a VM address; while waiting
 * for Clang this owner runs no guest code. Failure cannot replace an AOT
 * descriptor. Never unload a DSO once its pointers become reachable. */
static const Unit *prepare(BenderTable *env, BenderFunction *emit, Bender leaf, int reduction,
                           const char *artifact, const char **reason, Timings *times) {
    BenderFunction *fn=bender_unwrap_function(leaf);
    BenderFuncDef *d=fn->def;
    if (!unclaimed(fn)) { *reason="aot-priority"; return NULL; }
    if (d->bytecode_length<=0 || d->bytecode_length>128 || d->slotcount>32 ||
        d->environments_length || d->defs_length) { *reason="shape"; return NULL; }
    uint32_t words[128];
    int32_t length=d->bytecode_length;
    memcpy(words,d->bytecode,(size_t)length*sizeof(*words));
    Bender text;
    double t=now_ms();
    Bender input[]={leaf,bender_wrap_boolean(reduction)};
    int emitted=apply(env,emit,2,input,&text);
    times->emit_ms=now_ms()-t;
    if (!emitted || !bender_checktype(text,BENDER_STRING)) {
        *reason="emitter-refusal"; return NULL;
    }
    BenderString bytes=bender_unwrap_string(text);
    int32_t count=bender_string_length(bytes);
    if (count<=0 || count>256*1024) { *reason="output-size"; return NULL; }
    printf("compile %d\n",count);
    if (fwrite(bytes,1,(size_t)count,stdout)!=(size_t)count || fflush(stdout)) exit(2);
    char reply[16];
    if (!fgets(reply,sizeof(reply),stdin) || strcmp(reply,"ready\n")) {
        *reason="compiler-unavailable"; return NULL;
    }
#ifdef DESKTOP_JIT_TEST_GC
    bender_collect();
#endif
    struct stat st;
    if (lstat(artifact,&st) || !S_ISREG(st.st_mode) || st.st_size<=0 || st.st_size>8*1024*1024) {
        *reason="invalid-artifact"; return NULL;
    }
    t=now_ms();
    void *handle=dlopen(artifact,RTLD_NOW|RTLD_LOCAL|RTLD_FIRST);
    if (!handle) { fprintf(stderr,"bender-jit: %s\n",dlerror()); *reason="load-failed"; return NULL; }
    const Unit *(*get)(void)=(const Unit *(*)(void))dlsym(handle,"desktop_jit_unit");
    const Unit *u=get ? get() : NULL;
    times->load_ms=now_ms()-t;
    t=now_ms();
    const uint32_t layout[]=DESKTOP_LAYOUT;
    if (!u || u->version!=1 || u->bytes!=sizeof(Unit) || memcmp(u->layout,layout,sizeof(layout)) ||
        u->matches!=bender_native_matches || !u->entries || !u->ops || !u->code || u->code->known_capture_mask ||
        d!=fn->def || d->bytecode_length!=length || memcmp(words,d->bytecode,(size_t)length*sizeof(*words)) ||
        !unclaimed(fn) || !bender_native_matches(d,u->code) || !(u->code->region_mask[0]&1)) {
        dlclose(handle); *reason="descriptor-refusal"; return NULL;
    }
    /* No guest execution, mutation or publication between the full proof
     * above and commit. This host has no other VM/thread sharing the target. */
    if (!bender_native_register(fn,u->code)) { dlclose(handle); *reason="not-installed"; return NULL; }
    times->validate_ms=now_ms()-t;
    *reason="installed";
    return u;
}

int main(int argc,char **argv) {
    /* Trusted launcher supplies bounded counts, a source file and fresh
     * artifact path. Guest source is data for jit-form, never dofile'd. */
    double main_start=now_ms();
    if (argc<5 || argc>13) return fail("invalid host invocation");
    char *end;
    long hot=strtol(argv[2],&end,10); if (*end || hot<1 || hot>1000000) return fail("threshold");
    long total=strtol(argv[3],&end,10); if (*end || total<1 || total>1000000) return fail("calls");
    FILE *fp=fopen(argv[1],"rb");
    if (!fp) return fail("cannot read input");
    uint8_t src[4097]; size_t size=fread(src,1,sizeof(src),fp);
    int bad=ferror(fp) || size>4096 || memchr(src,0,size)!=NULL;
    fclose(fp); if (bad) return fail("invalid source size or NUL");
    Bender args[8]; int arity=argc-5;
    double nums[8];
    for (int i=0;i<arity;i++) {
        nums[i]=strtod(argv[i+5],&end);
        if (end==argv[i+5] || *end || !isfinite(nums[i])) return fail("expected finite numeric input");
    }
    if (bender_init()) return fail("cannot initialize VM");
    BenderTable *env=bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    if (bender_dostring(env,"(dofile \"tools/desktop-jit/front.ben\" :env (curenv))","<jit-driver>",NULL))
        return fail("cannot load frontend");
    Bender parse,emit,leaf;
    if (!bender_resolve(env,bender_csymbol("jit-form"),&parse) ||
        !bender_resolve(env,bender_csymbol("jit-unit"),&emit)) return fail("frontend bindings");
    Bender text=bender_stringv(src,(int32_t)size);
    bender_gcroot(text);
    if (!apply(env,bender_unwrap_function(parse),1,&text,&leaf) || !bender_checktype(leaf,BENDER_FUNCTION))
        return fail("unsupported function");
    bender_gcroot(leaf); bender_gcunroot(text);
    BenderFunction *fn=bender_unwrap_function(leaf);
    int kind=scalar_only(fn->def);
    if (!kind) return fail("outside closed scalar bytecode subset");
    if (arity!=fn->def->arity) return fail("wrong argument count");
    if (kind==2 && (arity!=3 || nums[0]<0 || nums[1]<nums[0] || nums[1]>1000000 ||
        floor(nums[0])!=nums[0] || floor(nums[1])!=nums[1] ||
        (nums[1]-nums[0])*total>500000000.0)) return fail("bounded reduction requires integral limits 0 <= start <= stop <= 1000000 and <=500M total iterations");
#ifdef DESKTOP_JIT_TEST_AOT
    extern const Unit *desktop_jit_unit(void);
    const Unit *aot=desktop_jit_unit();
    if (!bender_native_matches(fn->def,aot->code)) return fail("test linked AOT mismatch");
    bender_native_registry_add(aot->code);
#endif
    for (int i=0;i<arity;i++) args[i]=bender_wrap_number(nums[i]);
    const char *backend=getenv("BENDER_JIT");
    int enabled=backend && !strcmp(backend,"clang");
    const char *reason=enabled?"cold":backend && *backend?"unsupported-backend":"off";
    const Unit *u=NULL;
    int first=0;
    double jit_ms=0, cold_ms=0, after_ms=0, first_result_ms=0, first_native_ms=0, after_start=0;
    Timings times={0};
    uint64_t start_exits=0;
    Bender res=bender_wrap_nil(),reference=res;
    double cold_start=now_ms();
    for (long i=0;i<total;i++) {
        if (i==hot) {
            double t=now_ms();
            cold_ms=t-cold_start;
            if (enabled) {
                u=prepare(env,bender_unwrap_function(emit),leaf,kind==2,argv[4],&reason,&times);
                jit_ms=now_ms()-t;
            }
            if (u) start_exits=bender_native_exit_stat(JOP_RETURN);
            after_start=now_ms();
        }
        if (!apply(env,fn,arity,args,&res)) return fail("leaf failed");
        if (!bender_checktype(res,BENDER_NUMBER) && !bender_checktype(res,BENDER_BOOLEAN)) return fail("nonscalar result");
        if (!i) { reference=res; first_result_ms=now_ms()-main_start; }
        else if (memcmp(&res,&reference,sizeof(res))) return fail("result differed from interpreter");
        if (u && !first && u->entries()) { first=(int)(i+1); first_native_ms=now_ms()-main_start; }
    }
    if (total<=hot) cold_ms=now_ms()-cold_start;
    else after_ms=now_ms()-after_start;
    printf("result %s\n",bender_description(res));
    if (bender_checktype(res,BENDER_NUMBER)) {
        double x=bender_unwrap_number(res); uint64_t bits;
        memcpy(&bits,&x,sizeof(bits)); printf("number_bits %016" PRIx64 "\n",bits);
    }
#ifdef DESKTOP_JIT_TEST_AOT
    if (fn->def->native_code!=aot->code) return fail("AOT priority changed");
    printf("aot_entries %" PRIu64 "\n",aot->entries());
#endif
    printf("native_return_exits %" PRIu64 "\n",u?bender_native_exit_stat(JOP_RETURN)-start_exits:0);
    printf("first_result_ms %.6f\nfirst_native_ms %.6f\nemit_ms %.6f\nload_lookup_ms %.6f\nverify_install_ms %.6f\n",
           first_result_ms,first_native_ms,times.emit_ms,times.load_ms,times.validate_ms);
    printf("status %s\ncalls %ld\nfirst_native_call %d\nentries %" PRIu64 "\nops %" PRIu64
           "\njit_ms %.6f\ncold_calls_ms %.6f\nafter_threshold_calls_ms %.6f\n",
           reason,total,first,u?u->entries():0,u?u->ops():0,jit_ms,cold_ms,after_ms);
    bender_gcunroot(leaf); bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
    return 0;
}

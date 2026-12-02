/* AI-authored, closed single-owner desktop host. One process, one live
 * rooted target, one synchronous compiler rendezvous, no global publication. */
#include <bender.h>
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

typedef struct {
    uint32_t version, bytes, descriptor_bytes, word_bytes;
    const BenderNativeCode *code;
    uint64_t (*entries)(void);
    uint64_t (*ops)(void);
} Unit;

static double now_ms(void) { return clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW)*1e-6; }
static int fail(const char *s) { fprintf(stderr,"bender-jit: %s\n",s); return 2; }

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

/* Between completed calls only. No worker sees a VM address; while waiting
 * for Clang this owner runs no guest code. Failure cannot replace an AOT
 * descriptor. Never unload a DSO once its pointers become reachable. */
static const Unit *prepare(BenderTable *env, BenderFunction *emit, Bender leaf,
                           const char *artifact, const char **reason) {
    BenderFunction *fn=bender_unwrap_function(leaf);
    BenderFuncDef *d=fn->def;
    if (!unclaimed(fn)) { *reason="aot-priority"; return NULL; }
    if (d->bytecode_length<=0 || d->bytecode_length>128 || d->slotcount>32 ||
        d->environments_length || d->defs_length) { *reason="shape"; return NULL; }
    uint32_t words[128];
    int32_t length=d->bytecode_length;
    memcpy(words,d->bytecode,(size_t)length*sizeof(*words));
    Bender text;
    if (!apply(env,emit,1,&leaf,&text) || !bender_checktype(text,BENDER_STRING)) {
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
    struct stat st;
    if (lstat(artifact,&st) || !S_ISREG(st.st_mode) || st.st_size<=0 || st.st_size>8*1024*1024) {
        *reason="invalid-artifact"; return NULL;
    }
    void *handle=dlopen(artifact,RTLD_NOW|RTLD_LOCAL);
    if (!handle) { fprintf(stderr,"bender-jit: %s\n",dlerror()); *reason="load-failed"; return NULL; }
    const Unit *(*get)(void)=(const Unit *(*)(void))dlsym(handle,"desktop_jit_unit");
    const Unit *u=get ? get() : NULL;
    if (!u || u->version!=1 || u->bytes!=sizeof(Unit) || u->descriptor_bytes!=sizeof(BenderNativeCode) ||
        u->word_bytes!=sizeof(Bender) || !u->entries || !u->ops || !u->code ||
        d!=fn->def || d->bytecode_length!=length || memcmp(words,d->bytecode,(size_t)length*sizeof(*words)) ||
        !unclaimed(fn) || !bender_native_matches(d,u->code) || !(u->code->region_mask[0]&1)) {
        dlclose(handle); *reason="descriptor-refusal"; return NULL;
    }
    /* No guest execution, mutation or publication between the full proof
     * above and commit. This host has no other VM/thread sharing the target. */
    if (!bender_native_register(fn,u->code)) { dlclose(handle); *reason="not-installed"; return NULL; }
    *reason="installed";
    return u;
}

int main(int argc,char **argv) {
    /* Trusted launcher supplies bounded counts, a source file and fresh
     * artifact path. Guest source is data for jit-form, never dofile'd. */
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
    if (arity!=fn->def->arity) return fail("wrong argument count");
    for (int i=0;i<arity;i++) args[i]=bender_wrap_number(nums[i]);
    const char *backend=getenv("BENDER_JIT");
    int enabled=backend && !strcmp(backend,"clang");
    const char *reason=enabled?"cold":backend && *backend?"unsupported-backend":"off";
    const Unit *u=NULL;
    int first=0;
    double jit_ms=0, cold_ms=0, after_ms=0;
    Bender res=bender_wrap_nil(),reference=res;
    for (long i=0;i<total;i++) {
        if (enabled && i==hot) {
            double t=now_ms();
            u=prepare(env,bender_unwrap_function(emit),leaf,argv[4],&reason);
            jit_ms=now_ms()-t;
        }
        double t=now_ms();
        if (!apply(env,fn,arity,args,&res)) return fail("leaf failed");
        if (i<hot) cold_ms+=now_ms()-t; else after_ms+=now_ms()-t;
        if (!i) reference=res;
        else if (memcmp(&res,&reference,sizeof(res))) return fail("result differed from interpreter");
        if (u && !first && u->entries()) first=(int)(i+1);
    }
    printf("result %s\n",bender_description(res));
    printf("status %s\ncalls %ld\nfirst_native_call %d\nentries %" PRIu64 "\nops %" PRIu64
           "\njit_ms %.6f\ncold_calls_ms %.6f\nafter_threshold_calls_ms %.6f\n",
           reason,total,first,u?u->entries():0,u?u->ops():0,jit_ms,cold_ms,after_ms);
    bender_gcunroot(leaf); bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
    return 0;
}

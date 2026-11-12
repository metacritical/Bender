/* AI-authored actual generated-wrapper regression. The driver supplies the
 * frozen native.c path and exact source fixture path, never a simulated raw
 * kernel. All calls use real VM C-frame entry through a Bender thunk. */
#include <bender.h>
#include "state.h"
#include "gc.h"
#include "fiber.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#ifndef PURE_NATIVE_C
#error PURE_NATIVE_C must name the actual emitted native.c
#endif
#include PURE_NATIVE_C

static int error_pc_seen;
static Bender check_original_pc(int32_t argc, Bender *argv) {
    (void)argc; (void)argv;
    BenderFiber *fiber=bender_vm.fiber;
    int32_t offset=fiber->frame;
    while (offset) {
        BenderStackFrame *frame=bender_stack_frame(fiber->data+offset);
        if (frame->func && frame->func->def->name &&
                !bender_cstrcmp(frame->func->def->name,"half")) {
            BenderFuncDef *d=frame->func->def;
            assert(frame->pc==d->bytecode);
            assert(d->sourcemap[0].line==1 && d->sourcemap[0].column==65);
            error_pc_seen++;
            break;
        }
        offset=frame->prevframe;
    }
    return bender_wrap_nil();
}
static Bender worker_check(int32_t argc, Bender *argv) {
    bender_fixarity(argc,1);
    assert(bender_checktype(bender_native_leaf_original(n_guard_1_install),BENDER_NIL));
    Bender value=argv[0];
    n_guard_1_install(1,&value);
    bender_collect();
    assert(bender_equals(value,bender_native_leaf_original(n_guard_1_install)));
    return bender_wrap_boolean(1);
}

static Bender eval(BenderTable *env, const char *text) {
    Bender out;
    assert(BENDER_SIGNAL_OK == bender_dostring(env, text, "leaf-test-driver", &out));
    return out;
}
static Bender call(BenderTable *env, Bender function, int argc, Bender *args, int error) {
    bender_def(env, "test-callee", function, NULL);
    BenderArray *array = bender_array(argc);
    for (int i=0; i<argc; i++) bender_array_push(array, args[i]);
    bender_def(env, "test-args", bender_wrap_array(array), NULL);
    Bender out;
    int signal = bender_dostring(env, "(apply test-callee test-args)", "leaf-test-call", &out);
    assert((signal != BENDER_SIGNAL_OK) == error);
    return out;
}
static int same(Bender a, Bender b) {
    if (bender_checktype(a,BENDER_NUMBER) && bender_checktype(b,BENDER_NUMBER)) {
        double x=bender_unwrap_number(a), y=bender_unwrap_number(b);
        return (isnan(x) && isnan(y)) || (x==y && (x!=0 || signbit(x)==signbit(y)));
    }
    return bender_equals(a,b);
}
int main(int argc, char **argv) {
    assert(argc == 2);
    bender_init();
    BenderTable *env=bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender wrapper=bender_wrap_cfunction(n_guard_1_wrapper);
    Bender installer=bender_wrap_cfunction(n_guard_1_install);
    Bender safe[2]={bender_wrap_integer(7),bender_wrap_integer(2)};
    call(env,wrapper,2,safe,1); /* Missing original is fail-closed. */
    assert(!n_guard_1_hits && !n_guard_1_fallbacks);
    char source[8192];
    snprintf(source,sizeof(source),"(defn half [a b] (div a b))\n");
    Bender ignored;
    assert(BENDER_SIGNAL_OK==bender_dostring(env,source,argv[1],&ignored));
    Bender original;
    bender_resolve(env,bender_csymbol("half"),&original);
    assert(bender_checktype(original,BENDER_FUNCTION));
    BenderFunction *f=bender_unwrap_function(original);
    /* Read the exact original source form from the unchanged fixture so its
     * precise source-map column and hint metadata are retained. */
    FILE *file=fopen(argv[1],"rb"); assert(file);
    size_t count=fread(source,1,sizeof(source)-1,file);fclose(file);source[count]=0;
    char *newline=strchr(source,'\n');assert(newline);newline[1]=0;
    assert(BENDER_SIGNAL_OK==bender_dostring(env,source,argv[1],&ignored));
    bender_resolve(env,bender_csymbol("half"),&original);f=bender_unwrap_function(original);
    Bender installarg[1]={original};
    Bender installed=call(env,installer,1,installarg,0);
    assert(bender_unwrap_cfunction(installed)==n_guard_1_wrapper);
    call(env,installer,1,installarg,0);
    assert(bender_unwrap_function(bender_native_leaf_original(n_guard_1_install))==f);
    bender_collect();
    double cases[][2]={{7,2},{9,4},{2147483647,1},{-7,2},{7,-2},{7,0},{0,0},{-0.0,2},{7,-0.0},{7.5,2},{7,2.5},{INFINITY,2},{7,INFINITY},{NAN,2},{7,NAN},{2147483648.0,2},{7,-2147483649.0}};
    for (unsigned i=0;i<sizeof(cases)/sizeof(cases[0]);i++) {
        Bender args[2]={bender_wrap_number(cases[i][0]),bender_wrap_number(cases[i][1])};
        unsigned long long hits=n_guard_1_hits, fallbacks=n_guard_1_fallbacks;
        Bender expected=call(env,original,2,args,0);
        Bender actual=call(env,wrapper,2,args,0);
        assert(same(expected,actual));
        assert(n_guard_1_hits-hits==(i<3));
        assert(n_guard_1_fallbacks-fallbacks==(i>=3));
    }
    Bender bad[2]={bender_wrap_nil(),safe[1]};
    call(env,wrapper,2,bad,1);
    call(env,wrapper,1,safe,1);
    call(env,installer,1,&wrapper,1);
    call(env,installer,0,NULL,1);
    /* Same exact source/shape, different FUNCTION pointer cannot replace. */
    assert(BENDER_SIGNAL_OK==bender_dostring(env,source,argv[1],&ignored));
    Bender other;bender_resolve(env,bender_csymbol("half"),&other);
    assert(bender_unwrap_function(other)!=f);
    call(env,installer,1,&other,1);
    assert(bender_unwrap_function(bender_native_leaf_original(n_guard_1_install))==f);
    bender_def(env,"guarded",wrapper,NULL);
    bender_def(env,"pc-check",bender_wrap_cfunction(check_original_pc),NULL);
    bender_register("test/pure-leaf-worker-check",worker_check);
    bender_register("native/pure-leaf-install-1",n_guard_1_install);
    bender_def(env,"worker-check",bender_wrap_cfunction(worker_check),NULL);
    bender_def(env,"original-for-worker",original,NULL);
    Bender callback=eval(env,
      "(def marker @[0]) (def box @{:div (fn [self rhs] "
      "(put marker 0 (inc (marker 0))) (def fresh (array/new 200)) "
      "(gccollect) (+ (marker 0) rhs))}) (guarded box 2)");
    assert(bender_unwrap_number(callback)==3);
    assert(bender_unwrap_integer(eval(env,"(marker 0)"))==1);
    eval(env,"(put marker 0 0) (put box :div (fn [self rhs] "
         "(put marker 0 (inc (marker 0))) (pc-check) (gccollect) (error :once)))");
    Bender args[2]={eval(env,"box"),safe[1]};
    unsigned long long fallbacks=n_guard_1_fallbacks, hits=n_guard_1_hits;
    call(env,wrapper,2,args,1);
    assert(bender_unwrap_integer(eval(env,"(marker 0)"))==1);
    assert(n_guard_1_fallbacks==fallbacks+1 && n_guard_1_hits==hits);
    assert(error_pc_seen==1);
    /* Actual existing ev/thread transport: worker registry CFunctions travel,
     * but the authority table must start empty and install its own original. */
    eval(env,"(def transfer (ev/thread-chan 1)) "
      "(ev/thread (fn [payload] (ev/give (payload 0) ((payload 1) (payload 2)))) "
      "[transfer worker-check original-for-worker]) (assert (ev/take transfer))");
    assert(bender_unwrap_function(bender_native_leaf_original(n_guard_1_install))==f);
    puts("actual guarded leaf: native/domain/arity/type/install/callback-once/PC0/ev-thread passed");
    bender_deinit();
    return 0;
}

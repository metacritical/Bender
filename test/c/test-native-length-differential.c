/* AI-authored VM/native differential oracle using actual emitted fixtures.
 * Refusals enter a native prefix; quantum has real heap pending arguments. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include NATIVE_LENGTH_C

static int calls, mode, method_calls;
static BenderArray *effects;
static size_t callback(void *p, size_t n) {
    (void)p; (void)n;
    calls++;
    if (mode == 1) {
        BenderArray *a = bender_array(0);
        bender_gcroot(bender_wrap_array(a));
        bender_array_push(a, bender_cstringv("rooted"));
        bender_collect();
        assert(bender_equals(a->data[0], bender_cstringv("rooted")));
        bender_gcunroot(bender_wrap_array(a));
    }
    if (mode == 2) {
        bender_array_push(effects, bender_cstringv("observable-before-panic"));
        bender_panic("N1 mutation-then-panic");
    }
    return 17;
}
static Bender length_method(int32_t argc, Bender *argv) {
    assert(argc == 1 && bender_checktype(argv[0], BENDER_ABSTRACT));
    method_calls++;
    return bender_wrap_integer(23);
}
static int method_get(void *p, Bender key, Bender *out) {
    (void)p;
    if (bender_equals(key, bender_ckeywordv("length"))) {
        *out = bender_wrap_cfunction(length_method);
        return 1;
    }
    return 0;
}
static const BenderAbstractType with_length = {.name="n1-length-callback", .length=callback};
static const BenderAbstractType missing_length = {.name="n1-length-missing"};
static const BenderAbstractType with_method = {.name="n1-length-method", .get=method_get};

static BenderFunction *fn(const BenderNativeCode *code) {
    BenderFuncDef *d = bender_funcdef_alloc();
    d->slotcount=code->slotcount; d->arity=code->arity;
    d->min_arity=code->min_arity; d->max_arity=code->max_arity;
    d->flags=code->flags; d->bytecode_length=code->length;
    d->bytecode=bender_malloc((size_t)code->length*sizeof(uint32_t));
    memcpy(d->bytecode, code->words, (size_t)code->length*sizeof(uint32_t));
    assert(!bender_verify(d));
    BenderFunction *f=bender_thunk(d);
    bender_gcroot(bender_wrap_function(f));
    return f;
}

static void parity(Bender input, int signal, int callbacks, int methods, int success) {
    BenderFunction *f=fn(&nx_206_code);
    Bender a,b;
    effects->count=0; /* equivalent empty observable heap state for each arm */
    calls=method_calls=0;
    BenderSignal sa=bender_pcall(f,1,&input,&a,NULL);
    assert(calls==callbacks && method_calls==methods);
    assert(effects->count==(mode==2));
    if (mode==2) assert(bender_equals(effects->data[0],bender_cstringv("observable-before-panic")));
    int vm_effects=effects->count;
    effects->count=0; /* reset before native execution, do not replay VM state */
    bender_gcroot(a);
    assert(bender_native_register(f,&nx_206_code));
    uint64_t entries=nx_206_entries, prefix=nx_206_retired[0], len=nx_206_retired[1];
    calls=method_calls=0;
    BenderSignal sb=bender_pcall(f,1,&input,&b,NULL);
    assert(calls==callbacks && method_calls==methods);
    assert(effects->count==vm_effects && effects->count==(mode==2));
    if (mode==2) assert(bender_equals(effects->data[0],bender_cstringv("observable-before-panic")));
    assert(sa==sb && sa==signal && bender_equals(a,b));
    assert(nx_206_entries>entries && nx_206_retired[0]==prefix+1);
    assert(nx_206_retired[1]==len+success);
    for(int i=0;i<nx_206_code.length;i++) assert(!nx_206_retired_overflow[i]);
    if (signal==BENDER_SIGNAL_OK && callbacks) assert(bender_unwrap_integer(b)==17);
    if (methods) assert(bender_unwrap_integer(b)==23);
    printf("N1_PATH type=%d mode=%d signal=%d callback=%d method=%d entries=%llu prefix_retired=%llu len_retired=%llu effects_each_arm=%d reset_equal=1 overflow=0\n",(int)bender_type(input),mode,signal,callbacks,methods,(unsigned long long)(nx_206_entries-entries),(unsigned long long)(nx_206_retired[0]-prefix),(unsigned long long)(nx_206_retired[1]-len),effects->count);
    bender_gcunroot(a);
    bender_gcunroot(bender_wrap_function(f));
}

/* Match the source-level length-effects suite's DSE coverage with a hook
 * whose successful invocation is observable even when its result is dead. */
static void discarded_length(Bender input) {
    static const struct {
        int level;
        int no_coalesce;
        uint32_t generation;
    } cases[] = {
        {-1, 0, 3}, /* unoptimized reference */
        { 0, 0, 3}, /* DSE without value numbering */
        { 1, 0, 3}, /* DSE with value numbering */
        { 1, 1, 2}, /* generation-2 liveness */
    };
    BenderTable *core = bender_core_env(NULL);
    BenderTable *env = bender_table(0);
    bender_gcroot(bender_wrap_table(env));
    env->proto = core;

    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        bender_table_put(env, bender_ckeywordv("optimize"), bender_wrap_integer(cases[i].level));
        bender_table_put(env, bender_ckeywordv("no-coalesce-codegen"), bender_wrap_boolean(cases[i].no_coalesce));
        Bender compiled, out;
        assert(!bender_dostring(env, "(fn [x] (length x) :after)", "discarded-length.ben", &compiled));
        assert(bender_checktype(compiled, BENDER_FUNCTION));
        bender_gcroot(compiled);
        BenderFunction *f = bender_unwrap_function(compiled);
        BenderFuncDef *def = f->def;
        uint32_t generation = ((uint32_t) def->flags & BENDER_FUNCDEF_FLAG_CODEGEN_MASK)
                              >> BENDER_FUNCDEF_FLAG_CODEGEN_SHIFT;
        assert(generation == cases[i].generation);
        int lengths = 0;
        for (int32_t pc = 0; pc < def->bytecode_length; pc++) {
            lengths += (def->bytecode[pc] & 0x7F) == JOP_LENGTH;
        }
        assert(lengths == 1);

        effects->count = 0;
        mode = 0;
        calls = 0;
        assert(bender_pcall(f, 1, &input, &out, NULL) == BENDER_SIGNAL_OK);
        assert(calls == 1 && effects->count == 0);
        assert(bender_equals(out, bender_ckeywordv("after")));

        mode = 2;
        calls = 0;
        assert(bender_pcall(f, 1, &input, &out, NULL) == BENDER_SIGNAL_ERROR);
        assert(calls == 1 && effects->count == 1);
        assert(bender_equals(out, bender_cstringv("N1 mutation-then-panic")));
        assert(bender_equals(effects->data[0], bender_cstringv("observable-before-panic")));
        bender_gcunroot(compiled);
    }
    effects->count = 0;
    mode = 0;
    bender_gcunroot(bender_wrap_table(env));
    puts("AI-authored discarded source LEN callback test passed across DSE modes");
}

static void stepping(void) {
    BenderFunction *f=fn(&nx_201_code);
    Bender arg=bender_cstringv("hello"),a,b;
    BenderFiber *x=bender_fiber(f,64,1,&arg), *y=bender_fiber(f,64,1,&arg);
    bender_gcroot(bender_wrap_fiber(x)); bender_gcroot(bender_wrap_fiber(y));
    BenderSignal sx=bender_step(x,bender_wrap_nil(),&a);
    assert(bender_native_register(f,&nx_201_code));
    BenderSignal sy=bender_step(y,bender_wrap_nil(),&b);
    assert(sx==sy && bender_fiber_frame(x)->pc==bender_fiber_frame(y)->pc);
    for(int i=0;i<2;i++) assert(bender_equals(x->data[x->frame+i],y->data[y->frame+i]));
    bender_gcunroot(bender_wrap_fiber(x)); bender_gcunroot(bender_wrap_fiber(y));
    bender_gcunroot(bender_wrap_function(f));
}

static void breakpoints(void) {
    BenderFunction *f=fn(&nx_201_code);
    assert(bender_native_register(f,&nx_201_code));
    f->def->bytecode[0]|=128;
    Bender arg=bender_cstringv("abc"),out;
    BenderFiber *fiber=NULL;
    BenderSignal s=bender_pcall(f,1,&arg,&out,&fiber);
    assert(s==BENDER_SIGNAL_DEBUG && bender_fiber_frame(fiber)->pc==f->def->bytecode);
    f->def->bytecode[0]&=~128u;
    assert(bender_continue(fiber,bender_wrap_nil(),&out)==BENDER_SIGNAL_OK);
    assert(bender_unwrap_integer(out)==3);
    bender_gcunroot(bender_wrap_function(f));
}

static void same_park(BenderFiber *x, BenderFiber *y, BenderFunction *f, int budget, Bender arg) {
    assert(bender_fiber_frame(x)->pc==f->def->bytecode+5);
    assert(bender_fiber_frame(x)->pc==bender_fiber_frame(y)->pc);
    assert(x->flags==y->flags && x->stacktop==y->stacktop &&
           x->stackstart==y->stackstart && x->frame==y->frame);
    assert(x->stacktop-x->stackstart==2*budget && x->stacktop<=x->capacity);
    for(int i=0;i<4;i++) assert(bender_equals(x->data[x->frame+i],y->data[y->frame+i]));
    for(int i=x->stackstart;i<x->stacktop;i++) {
        assert(bender_equals(x->data[i],y->data[i]));
        assert(bender_equals(x->data[i],arg));
    }
    assert(bender_unwrap_integer(x->data[x->frame+1])==budget*4);
}

static void quantum(void) {
    for(int budget=1;budget<=2;budget++) {
        BenderFunction *f=fn(&nx_205_code);
        /* Heap array receiver is also each pending PUSH value. Rooted by both
         * fibers while parked; collect after parking with no standalone root. */
        Bender arg=bender_wrap_array(bender_array_n((Bender[]){bender_wrap_true(),bender_wrap_nil(),bender_wrap_false(),bender_wrap_integer(9)},4)),a,b;
        BenderFiber *x=bender_fiber(f,64,1,&arg),*y=bender_fiber(f,64,1,&arg);
        bender_gcroot(bender_wrap_fiber(x)); bender_gcroot(bender_wrap_fiber(y));
        f->def->native_code=NULL; bender_vm.quantum=1; bender_vm.quantum_inherit=budget;
        BenderSignal sx=bender_continue(x,bender_wrap_nil(),&a);
        assert(bender_native_register(f,&nx_205_code));
        uint64_t entries=nx_205_entries, len=nx_205_retired[2];
        bender_vm.quantum_inherit=budget;
        BenderSignal sy=bender_continue(y,bender_wrap_nil(),&b);
        assert(sx==BENDER_SIGNAL_INTERRUPT && sx==sy);
        assert(nx_205_entries>entries && nx_205_retired[2]==len+(uint64_t)budget);
        assert(!nx_205_retired_overflow[2]);
        same_park(x,y,f,budget,arg);
        bender_collect();
        same_park(x,y,f,budget,arg);
        printf("N1_QUANTUM budget=%d parked_pc=5 pending=%d start=%d top=%d frame=%d entries=%llu len_retired=%llu overflow=0 collected=1\n",budget,x->stacktop-x->stackstart,x->stackstart,x->stacktop,x->frame,(unsigned long long)(nx_205_entries-entries),(unsigned long long)(nx_205_retired[2]-len));
        bender_vm.quantum=0; f->def->native_code=NULL;
        assert(bender_continue(x,bender_wrap_nil(),&a)==BENDER_SIGNAL_OK);
        bender_gcroot(a);
        assert(bender_native_register(f,&nx_205_code));
        entries=nx_205_entries;
        assert(bender_continue(y,bender_wrap_nil(),&b)==BENDER_SIGNAL_OK);
        assert(nx_205_entries>entries && nx_205_retired[2]==len+5);
        assert(!nx_205_retired_overflow[2] && bender_equals(a,b));
        assert(bender_checktype(b,BENDER_TUPLE) && bender_tuple_length(bender_unwrap_tuple(b))==10);
        for(int i=0;i<10;i++) assert(bender_equals(bender_unwrap_tuple(b)[i],arg));
        assert(x->flags==y->flags && x->stacktop==y->stacktop && x->stackstart==y->stackstart && x->frame==y->frame);
        printf("N1_QUANTUM budget=%d completed_pending_tuple=10 entries_delta=%llu len_retired_total_delta=%llu overflow=0\n",budget,(unsigned long long)(nx_205_entries-entries),(unsigned long long)(nx_205_retired[2]-len));
        bender_gcunroot(a);
        bender_gcunroot(bender_wrap_fiber(x)); bender_gcunroot(bender_wrap_fiber(y));
        bender_gcunroot(bender_wrap_function(f));
    }
}

int main(void) {
    assert(!bender_init()); bender_vm.quantum=0;
    effects=bender_array(0); bender_gcroot(bender_wrap_array(effects));
    Bender hooked=bender_wrap_abstract(bender_abstract(&with_length,1)); bender_gcroot(hooked);
    mode=0; parity(hooked,BENDER_SIGNAL_OK,1,0,0);
    mode=1; parity(hooked,BENDER_SIGNAL_OK,1,0,0);
    mode=2; parity(hooked,BENDER_SIGNAL_ERROR,1,0,0); mode=0;
    Bender absent=bender_wrap_abstract(bender_abstract(&missing_length,1)); bender_gcroot(absent);
    parity(absent,BENDER_SIGNAL_ERROR,0,0,0); parity(bender_wrap_nil(),BENDER_SIGNAL_ERROR,0,0,0);
    Bender method=bender_wrap_abstract(bender_abstract(&with_method,1)); bender_gcroot(method);
    parity(method,BENDER_SIGNAL_OK,0,1,0);
    BenderArray *arr=bender_array(0); Bender input=bender_wrap_array(arr); bender_gcroot(input);
    parity(input,BENDER_SIGNAL_OK,0,0,1); bender_array_push(arr,bender_wrap_true());
    parity(input,BENDER_SIGNAL_OK,0,0,1); arr->count=0; parity(input,BENDER_SIGNAL_OK,0,0,1);
    BenderBuffer *buffer=bender_buffer(0); input=bender_wrap_buffer(buffer); bender_gcroot(input);
    parity(input,BENDER_SIGNAL_OK,0,0,1); bender_buffer_push_cstring(buffer,"abc");
    parity(input,BENDER_SIGNAL_OK,0,0,1); buffer->count=0; parity(input,BENDER_SIGNAL_OK,0,0,1);
    BenderTable *table=bender_table(0), *proto=bender_table(0);
    input=bender_wrap_table(table); bender_gcroot(input); table->proto=proto;
    bender_table_put(proto,bender_ckeywordv("inherited"),bender_wrap_true());
    parity(input,BENDER_SIGNAL_OK,0,0,1); bender_table_put(table,bender_ckeywordv("own"),bender_wrap_true());
    parity(input,BENDER_SIGNAL_OK,0,0,1); bender_table_put(table,bender_ckeywordv("own"),bender_wrap_nil());
    parity(input,BENDER_SIGNAL_OK,0,0,1);
    stepping(); breakpoints(); quantum();
    discarded_length(hooked);
    bender_deinit();
    puts("AI-authored LEN entered-native callback/method/error/GC/mutation/debug/nonempty-PUSH quantum differential passed");
    return 0;
}

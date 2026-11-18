/* AI-authored direct protocol guard adversaries. Included by the exact-source
 * harness after its fixtures; these are not generated-executor retirements or
 * substitutes for its real collector/finalizer differential cases. */
typedef struct {
    Bender *data;
    int32_t frame, top, start, capacity, flags;
} PrivateAdversarialSnapshot;

static PrivateAdversarialSnapshot private_adversarial_snapshot(BenderFiber *f) {
    PrivateAdversarialSnapshot s;
    s.frame=f->frame; s.top=f->stacktop; s.start=f->stackstart;
    s.capacity=f->capacity; s.flags=f->flags;
    s.data=malloc((size_t)s.capacity*sizeof(Bender)); assert(s.data);
    memcpy(s.data,f->data,(size_t)s.capacity*sizeof(Bender));
    return s;
}

static void private_adversarial_unchanged(BenderFiber *f,PrivateAdversarialSnapshot *s) {
    assert(f->frame==s->frame && f->stacktop==s->top && f->stackstart==s->start);
    assert(f->capacity==s->capacity && f->flags==s->flags);
    assert(!memcmp(f->data,s->data,(size_t)s->capacity*sizeof(Bender)));
    free(s->data);
}

/* All three invalid-ARGS entrypoints must refuse without fiber writes or
 * output writes, and each receives its own copy of the invalid packet. */
static void private_adversarial_args_refuse(BenderFiber *f,uint32_t *pc,
                                           BenderNativePrivateContext bad) {
    PrivateAdversarialSnapshot before=private_adversarial_snapshot(f);
    uint32_t *saved_pc=pc;
    BenderNativePrivateContext c=bad;
    double a=41,b=43;
    assert(!bender_native_private_args(&c,f,&pc,&a,&b)); assert(pc==saved_pc);
    assert(c.state==BENDER_NATIVE_PRIVATE_EMPTY && a==41 && b==43);
    c=bad;
    assert(!bender_native_private_result(&c,f,&pc,123)); assert(pc==saved_pc);
    assert(c.state==BENDER_NATIVE_PRIVATE_EMPTY);
    c=bad;
    BenderNativeStep step=BENDER_NATIVE_INTERRUPT;
    assert(!bender_native_private_dispatch(f,bender_fiber_frame(f)->func->def,&pc,&c,&step));
    assert(pc==saved_pc);
    assert(c.state==BENDER_NATIVE_PRIVATE_EMPTY && step==BENDER_NATIVE_INTERRUPT);
    private_adversarial_unchanged(f,&before);
}

static void private_adversarial_take_refuse(BenderFiber *f,uint32_t *pc,
                                           BenderNativePrivateContext bad) {
    PrivateAdversarialSnapshot before=private_adversarial_snapshot(f);
    uint32_t *saved_pc=pc;
    BenderNativePrivateContext c=bad;
    double value=47;
    assert(!bender_native_private_take(&c,f,&pc,&value)); assert(pc==saved_pc);
    assert(c.state==BENDER_NATIVE_PRIVATE_EMPTY && value==47);
    c=bad;
    BenderNativeStep step=BENDER_NATIVE_INTERRUPT;
    assert(!bender_native_private_dispatch(f,bender_fiber_frame(f)->func->def,&pc,&c,&step));
    assert(pc==saved_pc);
    assert(c.state==BENDER_NATIVE_PRIVATE_EMPTY && step==BENDER_NATIVE_INTERRUPT);
    private_adversarial_unchanged(f,&before);
}

static void private_adversarial_prepare_refuse(BenderFiber *f,uint32_t *pc,
                                              double a,double b) {
    PrivateAdversarialSnapshot before=private_adversarial_snapshot(f);
    uint32_t *saved_pc=pc;
    BenderNativePrivateContext c;
    bender_native_private_context_init(&c);
    assert(!bender_native_private_prepare(&c,f,&pc,a,b)); assert(pc==saved_pc);
    assert(c.state==BENDER_NATIVE_PRIVATE_EMPTY);
    private_adversarial_unchanged(f,&before);
}

/* Exercise the live symbolmap storage directly. Each mutation is restored before
 * the next check (and before any collector can observe the definition). */
#define PRIVATE_ADVERSARIAL_MAP_CODES(definition,ACTION) do { \
    BenderFuncDef *_d=(definition); \
    assert(_d->symbolmap && _d->symbolmap_length>0); \
    BenderSymbolMap *_m=&_d->symbolmap[0], _saved_map=*_m; \
    _m->birth_pc=UINT32_MAX; _m->death_pc=(uint32_t)_d->environments_length; \
    assert(bender_verify(_d)==10); ACTION; *_m=_saved_map; \
    _m->slot_index=(uint32_t)_d->slotcount; assert(bender_verify(_d)==11); ACTION; *_m=_saved_map; \
    _m->birth_pc=(uint32_t)_d->bytecode_length; assert(bender_verify(_d)==12); ACTION; *_m=_saved_map; \
    _m->death_pc=(uint32_t)_d->bytecode_length+1u; assert(bender_verify(_d)==13); ACTION; *_m=_saved_map; \
    _m->symbol=NULL; assert(bender_verify(_d)==14); ACTION; *_m=_saved_map; \
} while (0)

static void private_adversarial_cases(BenderTable *env) {
    assert(!mutation_kind && !gc_armed && !watch_budget);
    int enabled=bender_native_private_enabled();
    int continuation=bender_vm.native_continuation, force=bender_native_force_deopt;
    int quantum=bender_vm.quantum;
    BenderFiber *old_fiber=bender_vm.fiber;
    if (old_fiber) bender_gcroot(bender_wrap_fiber(old_fiber));
    bender_native_private_set_enabled(1); bender_vm.native_continuation=1;
    bender_native_force_deopt=0; bender_vm.quantum=0;
    configure(2);
    Bender argv[]={bender_wrap_function(functions[0]),bender_wrap_number(2),bender_wrap_number(3)};
    BenderFiber *f=bender_fiber(functions[3],128,3,argv); assert(f);
    bender_gcroot(bender_wrap_fiber(f)); bender_vm.fiber=f;
    uint32_t caller_index=(uint32_t)f->frame;
    BenderStackFrame *caller=bender_fiber_frame(f);
    uint32_t *pc=functions[3]->def->bytecode+specs[3]->push_pc;
    double producer=2+(int8_t)(codes[3]->words[0]>>24);
    f->data[f->frame+specs[3]->arg_slot[0]]=bender_wrap_number(producer);

    private_adversarial_prepare_refuse(f,pc,NAN,3);
    private_adversarial_prepare_refuse(f,pc,INFINITY,3);
    private_adversarial_prepare_refuse(f,pc,producer,-INFINITY);
    private_adversarial_prepare_refuse(f,pc,producer+1,3);
    private_adversarial_prepare_refuse(f,pc,producer,-0.0);
    Bender original_second=f->data[f->frame+specs[3]->arg_slot[1]];
    f->data[f->frame+specs[3]->arg_slot[1]]=bender_wrap_number(0.0);
    private_adversarial_prepare_refuse(f,pc,producer,-0.0); /* Equal value, different bits. */
    f->data[f->frame+specs[3]->arg_slot[1]]=original_second;
    PRIVATE_ADVERSARIAL_MAP_CODES(functions[3]->def,
        private_adversarial_prepare_refuse(f,pc,producer,3));
    bender_native_private_set_enabled(0);
    private_adversarial_prepare_refuse(f,pc,producer,3);
    bender_native_private_set_enabled(1);
    bender_vm.native_continuation=0;
    private_adversarial_prepare_refuse(f,pc,producer,3);
    bender_vm.native_continuation=1; bender_native_force_deopt=1;
    private_adversarial_prepare_refuse(f,pc,producer,3);
    bender_native_force_deopt=0;
    int32_t flags=f->flags;
    f->flags|=BENDER_FIBER_BREAKPOINT;
    private_adversarial_prepare_refuse(f,pc,producer,3); f->flags=flags;
    int32_t trace=functions[3]->gc.flags;
    functions[3]->gc.flags|=BENDER_FUNCFLAG_TRACE;
    private_adversarial_prepare_refuse(f,pc,producer,3); functions[3]->gc.flags=trace;
    BenderTable *profile=bender_vm.profile_table;
    bender_vm.profile_table=env;
    private_adversarial_prepare_refuse(f,pc,producer,3); bender_vm.profile_table=profile;
    uint32_t original_word=functions[3]->def->bytecode[0];
    functions[3]->def->bytecode[0]=original_word^UINT32_C(0x1000000);
    private_adversarial_prepare_refuse(f,pc,producer,3);
    functions[3]->def->bytecode[0]=original_word;

    BenderNativePrivateContext c;
    bender_native_private_context_init(&c);
    assert(bender_native_private_prepare(&c,f,&pc,producer,3));
    assert(c.state==BENDER_NATIVE_PRIVATE_PRODUCED);
    BenderNativePrivateContext produced=c;
    c.args[0]+=1;
    PrivateAdversarialSnapshot before=private_adversarial_snapshot(f);
    assert(!bender_native_private_push2(&c,f,&pc,NULL));
    assert(c.state==BENDER_NATIVE_PRIVATE_EMPTY);
    private_adversarial_unchanged(f,&before);
    c=produced;
    /* This runs the original push collection check, without an armed observer.
     * No pre-push stack/frame pointer is reused after possible reallocation. */
    assert(bender_native_private_push2(&c,f,&pc,NULL));
    assert(c.state==BENDER_NATIVE_PRIVATE_PUSHED && pc==functions[3]->def->bytecode+2);
    BenderNativePrivateContext pushed=c;
    c.arg_bits[0]^=1;
    before=private_adversarial_snapshot(f);
    assert(!bender_native_private_call(&c,f,&pc));
    assert(c.state==BENDER_NATIVE_PRIVATE_EMPTY);
    private_adversarial_unchanged(f,&before);
    c=pushed;
    assert(bender_native_private_call(&c,f,&pc)==1);
    assert(c.state==BENDER_NATIVE_PRIVATE_ARGS && pc==functions[0]->def->bytecode);
    BenderNativePrivateContext args=c;
    double a=0,b=0;
    assert(bender_native_private_args(&c,f,&pc,&a,&b) && a==producer && b==3);
    PRIVATE_ADVERSARIAL_MAP_CODES(functions[0]->def, private_adversarial_args_refuse(f,pc,args));
    PRIVATE_ADVERSARIAL_MAP_CODES(functions[3]->def, private_adversarial_args_refuse(f,pc,args));

    c=args; c.args[0]+=1; private_adversarial_args_refuse(f,pc,c);
    c=args; c.args[0]=NAN; private_adversarial_args_refuse(f,pc,c);
    c=args; c.args[1]=INFINITY; private_adversarial_args_refuse(f,pc,c);
    c=args; c.arg_bits[0]^=1; private_adversarial_args_refuse(f,pc,c);
    c=args; c.caller_frame=UINT32_MAX; private_adversarial_args_refuse(f,pc,c);
    c=args; c.arg_base++; private_adversarial_args_refuse(f,pc,c);
    c=args; c.callee_frame=caller_index; private_adversarial_args_refuse(f,pc,c);
    BenderStackFrame *child=bender_fiber_frame(f);
    uint32_t *saved_pc=child->pc;
    child->pc=saved_pc+1; private_adversarial_args_refuse(f,pc,args); child->pc=saved_pc;
    int32_t saved=child->flags;
    child->flags|=BENDER_STACKFRAME_TAILCALL;
    private_adversarial_args_refuse(f,pc,args); child->flags=saved;
    saved=child->prevframe; child->prevframe++;
    private_adversarial_args_refuse(f,pc,args); child->prevframe=saved;
    caller=bender_stack_frame(f->data+caller_index);
    saved=caller->flags; caller->flags^=BENDER_STACKFRAME_TAILCALL;
    private_adversarial_args_refuse(f,pc,args); caller->flags=saved;
    saved=caller->prevframe; caller->prevframe++;
    private_adversarial_args_refuse(f,pc,args); caller->prevframe=saved;
    saved=f->stacktop; f->stacktop--;
    private_adversarial_args_refuse(f,pc,args); f->stacktop=saved;
    saved=f->stackstart; f->stackstart--;
    private_adversarial_args_refuse(f,pc,args); f->stackstart=saved;
    trace=functions[0]->gc.flags; functions[0]->gc.flags|=BENDER_FUNCFLAG_TRACE;
    private_adversarial_args_refuse(f,pc,args); functions[0]->gc.flags=trace;
    trace=functions[3]->gc.flags; functions[3]->gc.flags|=BENDER_FUNCFLAG_TRACE;
    private_adversarial_args_refuse(f,pc,args); functions[3]->gc.flags=trace;
    bender_native_private_set_enabled(0);
    private_adversarial_args_refuse(f,pc,args); bender_native_private_set_enabled(1);

    Bender original_dest=f->data[f->frame+specs[0]->result_slot];
    const double nonfinite[]={NAN,INFINITY,-INFINITY};
    for (size_t k=0;k<sizeof nonfinite/sizeof *nonfinite;k++) {
        c=args;
        assert(bender_native_private_result(&c,f,&pc,nonfinite[k]));
        assert(c.state==BENDER_NATIVE_PRIVATE_EMPTY && pc==functions[0]->def->bytecode);
        same_value(f->data[f->frame+specs[0]->result_slot],bender_wrap_number(nonfinite[k]));
        f->data[f->frame+specs[0]->result_slot]=original_dest;
    }
    c=args;
    assert(bender_native_private_result(&c,f,&pc,6));
    assert(c.state==BENDER_NATIVE_PRIVATE_RESULT && pc==functions[0]->def->bytecode);
    same_value(f->data[f->frame+specs[0]->result_slot],bender_wrap_number(6));
    pc=functions[0]->def->bytecode+specs[0]->ret_pc;
    /* Public pop deliberately has no collector callback. Its established
     * eager saved-PC commit creates the same postcollection caller frontier. */
    assert(bender_native_ret_pop(f,&pc));
    assert(pc==functions[3]->def->bytecode+specs[3]->post_pc);
    BenderNativePrivateContext result=c;
    c=result; c.result+=1; private_adversarial_take_refuse(f,pc,c);
    c=result; c.result=NAN; private_adversarial_take_refuse(f,pc,c);
    c=result; c.result_bits^=1; private_adversarial_take_refuse(f,pc,c);
    caller=bender_fiber_frame(f); saved_pc=caller->pc;
    caller->pc=functions[3]->def->bytecode+specs[3]->call_pc;
    private_adversarial_take_refuse(f,pc,result); caller->pc=saved_pc;
    saved=caller->flags; caller->flags^=BENDER_STACKFRAME_TAILCALL;
    private_adversarial_take_refuse(f,pc,result); caller->flags=saved;
    saved=caller->prevframe; caller->prevframe++;
    private_adversarial_take_refuse(f,pc,result); caller->prevframe=saved;
    saved=f->stacktop; f->stacktop++;
    private_adversarial_take_refuse(f,pc,result); f->stacktop=saved;
    saved=f->stackstart; f->stackstart++;
    private_adversarial_take_refuse(f,pc,result); f->stackstart=saved;
    Bender boxed=f->data[f->frame+specs[3]->result_slot];
    f->data[f->frame+specs[3]->result_slot]=bender_wrap_number(7);
    private_adversarial_take_refuse(f,pc,result);
    f->data[f->frame+specs[3]->result_slot]=boxed;
    /* Only the resumed caller is required here. The child frame has popped. */
    PRIVATE_ADVERSARIAL_MAP_CODES(functions[3]->def, private_adversarial_take_refuse(f,pc,result));
    c=result; double value=0;
    assert(bender_native_private_take(&c,f,&pc,&value) && value==6);
    assert(c.state==BENDER_NATIVE_PRIVATE_EMPTY);
    same_value(f->data[f->frame+specs[3]->result_slot],boxed);

    /* Restore dynamic state before roots can be released or another VM runs. */
    bender_vm.fiber=old_fiber; bender_vm.quantum=quantum;
    bender_vm.native_continuation=continuation; bender_native_force_deopt=force;
    bender_native_private_set_enabled(enabled);
    bender_gcunroot(bender_wrap_fiber(f));
    if (old_fiber) bender_gcunroot(bender_wrap_fiber(old_fiber));
}

#undef PRIVATE_ADVERSARIAL_MAP_CODES

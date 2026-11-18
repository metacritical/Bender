/* AI-authored boundary adversaries, included by native-private-call.c.
 * Actual sweep finalizers only mutate valid existing words/boxed fields.
 * Re-entry, caught errors and backing-storage growth run AFTER collection. */
static BenderAbstractType boundary_observer;
static int boundary_active, boundary_stage, boundary_action, boundary_armed, boundary_seen;
static int boundary_event_count, boundary_reentering, boundary_frame, boundary_mode;
static uint32_t boundary_saved_word;
static uint32_t *boundary_word;
static uint32_t boundary_saved_trace;
static int boundary_finalizer(void *data,size_t size) {
    (void)data; (void)size;
    BenderFiber *f=bender_vm.fiber;
    assert(boundary_armed && f && f->frame==boundary_frame);
    if (boundary_action==1 || boundary_action==2 || boundary_action==3) {
        assert(boundary_word); *boundary_word=boundary_saved_word;
        if (boundary_action==1) *boundary_word=(*boundary_word&~UINT32_C(127))|8; /* SUB */
        if (boundary_action==2) *boundary_word=(*boundary_word&~UINT32_C(127))|10; /* MUL */
        if (boundary_action==3) *boundary_word|=128;
        bender_native_invalidate(); /* Supported in-place word mutation contract. */
    }
    if (boundary_action==4) functions[0]->gc.flags|=BENDER_FUNCFLAG_TRACE;
    boundary_seen++; return 0;
}
static void boundary_nested(BenderFiber *outer,int error) {
    boundary_reentering=1;
    Bender argv[]={bender_wrap_function(functions[0]),
                   error ? bender_cstringv("nested error") : bender_wrap_number(10),
                   bender_wrap_number(20)};
    bender_gcroot(argv[1]);
    BenderFiber *f=bender_fiber(functions[3],128,3,argv); assert(f);
    bender_gcroot(bender_wrap_fiber(f));
    uint64_t prep=hooks[3][0],args=hooks[0][1],take=hooks[3][2];
    Bender out; BenderSignal sig=bender_continue(f,bender_wrap_nil(),&out);
    assert(sig==(error ? BENDER_SIGNAL_ERROR : BENDER_SIGNAL_OK));
    if (!error) same_value(out,bender_wrap_number(33));
    if (boundary_mode==2 && EXPECT_PRIVATE) {
        assert(hooks[3][0]-prep==(uint64_t)!error);
#ifndef TEST_CHAIN_ONE
        assert(hooks[0][1]-args==(uint64_t)!error && hooks[3][2]-take==(uint64_t)!error);
#endif
    }
    assert(bender_vm.fiber==outer);
    bender_gcunroot(bender_wrap_fiber(f)); bender_gcunroot(argv[1]);
    boundary_reentering=0;
}
static void private_boundary_gate(BenderFiber *f,int stage,int phase) {
    if (!boundary_active || boundary_reentering || stage!=boundary_stage) return;
    BenderFunction *expected=stage==1 ? functions[0] : functions[3];
    if (bender_fiber_frame(f)->func!=expected) return;
    if (!phase) {
        assert(!boundary_armed); boundary_armed=1; boundary_seen=0; boundary_frame=f->frame;
        (void)bender_abstract(&boundary_observer,1); bender_vm.next_collection=SIZE_MAX;
    } else {
        assert(boundary_armed && boundary_seen==1); boundary_armed=0; boundary_event_count++;
        if (boundary_action==5) {
            int old=f->capacity; Bender saved[64];
            BenderFuncDef *d=bender_fiber_frame(f)->func->def; assert(d->slotcount<=64);
            memcpy(saved,f->data+f->frame,(size_t)d->slotcount*sizeof(Bender));
            bender_fiber_setcapacity(f,old+4096);
            assert(f->capacity==old+4096);
            for (int s=0;s<d->slotcount;s++) same_value(saved[s],f->data[f->frame+s]);
        }
        if (boundary_action==6 || boundary_action==7) boundary_nested(f,boundary_action==7);
        if (boundary_action==8) bender_panic("private boundary injected panic");
    }
}
static void boundary_restore(void) {
    boundary_active=0;
    if (boundary_word) { *boundary_word=boundary_saved_word; bender_native_invalidate(); }
    functions[0]->gc.flags=boundary_saved_trace;
    for (int k=0;k<4;k++) functions[k]->def->native_code=NULL;
    boundary_word=NULL;
}
static void boundary_run(int stage,int action,double expected) {
    int first_mode=0;
    if (action==5) {
        /* Synthetic backing-storage replacement is guaranteed only by the
         * enabled private route's explicit post-GC pointer reload. It is NOT
         * a valid pure-VM/public-core collector callback parity experiment. */
#if !EXPECT_PRIVATE || defined(TEST_CHAIN_ONE)
        printf("boundary growth stage=%d skipped: private packet route unavailable\n",stage);
        return;
#else
        first_mode=2;
#endif
    }
    Bender results[3];
    for (int mode=first_mode;mode<3;mode++) {
        configure(mode); boundary_mode=mode; boundary_stage=stage; boundary_action=action;
        boundary_active=1; boundary_armed=boundary_seen=boundary_event_count=0;
        boundary_saved_trace=functions[0]->gc.flags;
        boundary_word=action<=3 ? functions[0]->def->bytecode : NULL;
        if (boundary_word) boundary_saved_word=*boundary_word;
        Bender argv[]={bender_wrap_function(functions[0]),bender_wrap_number(2),bender_wrap_number(3)};
        BenderFiber *f=bender_fiber(functions[3],128,3,argv); assert(f);
        bender_gcroot(bender_wrap_fiber(f));
        uint64_t prefix=retired[3][0],push=retired[3][1],args=hooks[0][1],take=hooks[3][2];
        BenderSignal sig=bender_continue(f,bender_wrap_nil(),results+mode);
        if (boundary_armed || boundary_event_count!=1) {
            BenderStackFrame *fr=bender_fiber_frame(f); int role=-1, pc=-1;
            for (int k=0;k<4;k++) if (fr->func==functions[k]) role=k;
            if (fr->func && fr->func->def && fr->pc)
                pc=(int)(fr->pc-fr->func->def->bytecode);
            fprintf(stderr,"boundary mismatch stage=%d action=%d mode=%d armed=%d events=%d seen=%d sig=%d role=%d pc=%d frame=%d\n",
                    stage,action,mode,boundary_armed,boundary_event_count,boundary_seen,(int)sig,role,pc,f->frame);
        }
        assert(!boundary_armed && boundary_event_count==1);
        /* A breakpoint is observed at the unchanged original callee PC0.
         * Clearing it resumes there without repeating caller prefix/push. */
        if (action==3) {
            assert(sig==BENDER_SIGNAL_DEBUG && bender_fiber_frame(f)->func==functions[0]);
            assert(frame_pc(f)==0); *boundary_word=boundary_saved_word; bender_native_invalidate();
            boundary_active=0;
            sig=bender_continue(f,bender_wrap_nil(),results+mode);
        }
        if (action==8) {
            assert(stage==1 && sig==BENDER_SIGNAL_ERROR);
            assert(bender_fiber_frame(f)->func==functions[0] && frame_pc(f)==0);
            BenderStackFrame *child=bender_fiber_frame(f);
            BenderStackFrame *parent=bender_stack_frame(f->data+child->prevframe);
            assert(parent->func==functions[3] && parent->pc==functions[3]->def->bytecode+2);
            results[mode]=bender_wrap_nil();
        } else {
            assert(sig==BENDER_SIGNAL_OK); same_value(results[mode],bender_wrap_number(expected));
        }
        if (mode==2 && EXPECT_PRIVATE && action<=4) {
            assert(retired[3][0]-prefix==1 && retired[3][1]-push==1);
            assert(hooks[0][1]==args && hooks[3][2]==take);
        }
#ifndef TEST_CHAIN_ONE
        if (mode==2 && EXPECT_PRIVATE && action>=5 && action<=7) {
            uint64_t exchanges=action==6 ? 2 : 1;
            assert(hooks[0][1]-args==exchanges && hooks[3][2]-take==exchanges);
        }
#endif
        bender_gcunroot(bender_wrap_fiber(f)); boundary_restore();
    }
    if (!first_mode) {
        same_value(results[0],results[1]); same_value(results[0],results[2]);
    }
}
static int boundary_cfun_calls;
static Bender boundary_cfun(int32_t argc,Bender *argv) {
    boundary_cfun_calls++; bender_fixarity(argc,2);
    return bender_wrap_number(bender_getnumber(argv,0)+bender_getnumber(argv,1));
}
static void boundary_dynamic(Bender callee,int error) {
    bender_gcroot(callee);
    for (int mode=0;mode<3;mode++) {
        configure(mode); boundary_cfun_calls=0;
        Bender argv[]={callee,bender_wrap_number(2),bender_wrap_number(3)};
        BenderFiber *f=bender_fiber(functions[3],128,3,argv); assert(f);
        bender_gcroot(bender_wrap_fiber(f));
        uint64_t args=hooks[0][1],take=hooks[3][2];
        Bender out; BenderSignal sig=bender_continue(f,bender_wrap_nil(),&out);
        assert(sig==(error ? BENDER_SIGNAL_ERROR : BENDER_SIGNAL_OK));
        assert(hooks[0][1]==args && hooks[3][2]==take);
        if (!error) { same_value(out,bender_wrap_number(8)); assert(boundary_cfun_calls==1); }
        bender_gcunroot(bender_wrap_fiber(f));
    }
    bender_gcunroot(callee);
}
static void boundary_autosuspend(void) {
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
    for (int mode=1;mode<3;mode++) {
        configure(mode);
        Bender argv[]={bender_wrap_function(functions[0]),bender_wrap_number(2),bender_wrap_number(3)};
        BenderFiber *f=bender_fiber(functions[3],128,3,argv); assert(f);
        bender_gcroot(bender_wrap_fiber(f));
        bender_interpreter_interrupt(NULL);
        Bender out; BenderSignal sig=bender_continue(f,bender_wrap_nil(),&out);
        assert(sig==BENDER_SIGNAL_INTERRUPT);
        bender_interpreter_interrupt_handled(NULL);
        assert(bender_continue(f,bender_wrap_nil(),&out)==BENDER_SIGNAL_OK);
        same_value(out,bender_wrap_number(8)); bender_gcunroot(bender_wrap_fiber(f));
    }
#endif
}
static void private_boundary_cases(BenderTable *env) {
    boundary_observer.name="test/private-boundary-observer"; boundary_observer.gc=boundary_finalizer;
    boundary_run(0,1,2); /* Pending pair copied before leaf ADD becomes SUB. */
    boundary_run(1,2,11); /* Child exists before ADD becomes MUL. */
    boundary_run(0,3,8); /* Breakpoint declines at original child PC0. */
    boundary_run(0,4,8); /* Traced leaf cannot consume a raw packet. */
    for (int stage=0;stage<3;stage++) {
        boundary_run(stage,5,8); /* Supported fiber->data capacity replacement. */
        boundary_run(stage,6,8); /* Post-GC nested successful private exchange. */
        boundary_run(stage,7,8); /* Post-GC caught nested ordinary VM error. */
    }
    boundary_run(1,8,0); /* Legal post-GC uncaught panic unwinds automatic cache. */
    differential(0,bender_wrap_number(2),bender_wrap_number(3),0,0,0);
    boundary_dynamic(bender_wrap_cfunction(boundary_cfun),0);
    assert(!bender_dostring(env,"(defn private-wrong-arity [only] only)","boundary-arity",NULL));
    boundary_dynamic(bender_wrap_function(lookup(env,"private-wrong-arity")),1);
    boundary_autosuspend();
}

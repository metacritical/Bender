/* AI-authored regression for the real collector's saved caller CALL PC.
 * The phase hook never fixes or rewrites a PC. An unreachable abstract observes
 * the active VM fiber DURING the actual major collection triggered at return. */
#include "state.h"
#include "fiber.h"
#include "native_frame.h"
#include "superops.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include NATIVE_RETURN_PIPELINE_C
#include NATIVE_RETURN_EXPLICIT_C
static BenderFunction *functions[5];
static const char *names[]={"return-gc-add","return-gc-nil","return-gc-value","return-gc-wrapper","return-gc-chain"};
static const BenderNativeCode *codes[]={&nx_500_code,&nx_501_code,&nx_502_code,&nx_503_code,&nx_504_code};
static BenderTable *env;
static int watching, active_path, armed, finalized, events[2][2], run_native;
static int direct_events[2];
static int call_pc, destination, capture_frame, capture_slots, capture_flags, capture_top, capture_start;
static Bender snapshot[64], vm_snapshot[64];
static int compare_modes, vm_snapshot_count, vm_frame, vm_flags, vm_top, vm_start;
static int saved_calls[2][256], call_counts[2];
static BenderAbstractType observer_type;
static void same_value(Bender a,Bender b) {
    assert(bender_type(a)==bender_type(b));
    if (bender_checktype(a,BENDER_NUMBER)) {
        double x=bender_unwrap_number(a),y=bender_unwrap_number(b); assert(!memcmp(&x,&y,sizeof x));
    } else assert(bender_equals(a,b));
}
static int observed(BenderFiber *f) {
    return watching && f && bender_fiber_frame(f)->func==functions[3];
}
static void assert_capture(BenderFiber *f) {
    BenderStackFrame *fr=bender_fiber_frame(f);
    assert(fr->func==functions[3] && fr->pc==fr->func->def->bytecode+call_pc);
    assert(f->frame==capture_frame && f->flags==capture_flags);
    assert(f->stacktop==capture_top && f->stackstart==capture_start);
    for (int s=0;s<capture_slots;s++) same_value((f->data+f->frame)[s],snapshot[s]);
}
static int observer_finalize(void *data,size_t size) {
    (void)data; (void)size;
    assert(armed && bender_vm.fiber && observed(bender_vm.fiber));
    assert_capture(bender_vm.fiber); finalized++; return 0;
}
void test_return_gc_hook(BenderFiber *f,int native_path,int phase) {
    if (!observed(f)) return;
    /* A return-only hook in the runtime excludes frame elision, even when
     * a generated caller was compiled without that hook. */
    assert(bender_native_vm_gate_hook && !bender_native_branch_room(f));
    assert(native_path>=0 && native_path<=2); assert(phase==0 || phase==1);
    BenderStackFrame *fr=bender_fiber_frame(f);
    int pc=(int)(fr->pc-fr->func->def->bytecode);
    assert(pc==call_pc); /* This exact assertion fails on the inherited bug. */
    if (!phase) {
        assert(!armed); active_path=native_path; finalized=0;
        capture_frame=f->frame; capture_flags=f->flags;
        capture_top=f->stacktop; capture_start=f->stackstart;
        capture_slots=fr->func->def->slotcount; assert(capture_slots<=64);
        for (int s=0;s<capture_slots;s++) snapshot[s]=(f->data+f->frame)[s];
        /* Explicit roots protect comparison data but do not alter the fiber's
         * own saved PC. The result must already be installed before collection. */
        for (int s=0;s<capture_slots;s++) bender_gcroot(snapshot[s]);
        if (compare_modes) {
            if (!run_native) {
                vm_snapshot_count=capture_slots;
                vm_frame=capture_frame; vm_flags=capture_flags;
                vm_top=capture_top; vm_start=capture_start;
                for (int s=0;s<capture_slots;s++) {
                    vm_snapshot[s]=snapshot[s]; bender_gcroot(vm_snapshot[s]);
                }
            } else {
                assert(capture_slots==vm_snapshot_count && capture_frame==vm_frame);
                assert(capture_flags==vm_flags && capture_top==vm_top && capture_start==vm_start);
                for (int s=0;s<capture_slots;s++) same_value(snapshot[s],vm_snapshot[s]);
            }
        }
        assert(call_counts[run_native]<256);
        saved_calls[run_native][call_counts[run_native]++]=pc;
        armed=1; (void)bender_abstract(&observer_type,1);
        bender_vm.next_collection=SIZE_MAX;
    } else {
        assert(armed && active_path==native_path && finalized==1);
        assert_capture(f);
        for (int s=0;s<capture_slots;s++) bender_gcunroot(snapshot[s]);
        armed=0;
    }
    if (native_path==2) direct_events[phase]++;
    events[native_path!=0][phase]++;
}
static BenderFunction *lookup(const char *name) {
    Bender value; assert(bender_resolve(env,bender_csymbol(name),&value));
    assert(bender_checktype(value,BENDER_FUNCTION)); return bender_unwrap_function(value);
}
static char *read_source(const char *path) {
    FILE *fp=fopen(path,"rb"); assert(fp); assert(!fseek(fp,0,SEEK_END));
    long n=ftell(fp); assert(n>=0); rewind(fp);
    char *text=malloc((size_t)n+1); assert(text);
    assert(fread(text,1,(size_t)n,fp)==(size_t)n); fclose(fp); text[n]=0; return text;
}
static void set_native(int enabled) {
    for (int k=0;k<5;k++) {
        functions[k]->def->native_code=NULL;
        if (enabled) assert(bender_native_register(functions[k],codes[k]));
    }
}
static void discover_call(void) {
    BenderFuncDef *d=functions[3]->def; int found=0;
    for (int pc=0;pc<d->bytecode_length;pc++) {
        uint32_t word=d->bytecode[pc]; int op=word&0x7F;
        if (op==JOP_CALL || bender_superop_is_call_op(op)) {
            found++; call_pc=pc; destination=(word>>8)&0xFF;
        }
    }
    assert(found==1 && call_pc+1<d->bytecode_length);
}
static BenderFiber *wrapper_fiber(Bender callee,Bender a,Bender b,Bender root) {
    Bender args[]={callee,a,b,root};
    BenderFiber *f=bender_fiber(functions[3],128,4,args); assert(f);
    bender_gcroot(bender_wrap_fiber(f)); return f;
}
static void wrapper_case(int leaf,Bender a,Bender b,int expected_error,int budget,int autosuspend) {
    bender_gcroot(a); bender_gcroot(b); compare_modes=!expected_error; vm_snapshot_count=0;
    Bender root=bender_wrap_table(bender_table(1)); bender_gcroot(root);
    bender_table_put(bender_unwrap_table(root),bender_ckeywordv("alive"),bender_wrap_integer(97));
    Bender values[2]; BenderSignal sig[2]; call_counts[0]=call_counts[1]=0;
    for (int mode=0;mode<2;mode++) {
        set_native(mode); run_native=mode;
        BenderFiber *f=wrapper_fiber(bender_wrap_function(functions[leaf]),a,b,root);
        uint64_t returns=bender_vm.native_returns;
        int old_native=events[1][0],old_vm=events[0][0];
        int finished=0;
        for (int resume=0;resume<128;resume++) {
            int q=(budget==1 && resume) || (autosuspend && resume) ? 0 : budget;
            bender_vm.quantum=q!=0; bender_vm.quantum_inherit=q;
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
            if (autosuspend && !resume) bender_interpreter_interrupt(NULL);
#endif
            watching=1; sig[mode]=bender_continue(f,bender_wrap_nil(),values+mode); watching=0;
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
            if (autosuspend && !resume) bender_interpreter_interrupt_handled(NULL);
#endif
            if (sig[mode]!=BENDER_SIGNAL_INTERRUPT) { finished=1; break; }
            assert(!armed); bender_collect();
        }
        assert(finished); bender_vm.quantum=0; bender_vm.quantum_inherit=0;
        assert(!armed);
        assert((sig[mode]==BENDER_SIGNAL_ERROR)==expected_error);
        if (!expected_error) {
            assert(sig[mode]==BENDER_SIGNAL_OK && call_counts[mode]==1);
            assert(events[mode][0]>(mode ? old_native : old_vm));
            if (mode) assert(bender_vm.native_returns>returns);
            assert(bender_checktype(values[mode],BENDER_TUPLE));
            const Bender *tuple=bender_unwrap_tuple(values[mode]);
            same_value(tuple[2],root);
            same_value(tuple[1],bender_wrap_number(bender_unwrap_number(b)+1));
            if (leaf==0) same_value(tuple[0],bender_wrap_number(bender_unwrap_number(a)+bender_unwrap_number(b)));
            else if (leaf==1) same_value(tuple[0],bender_wrap_nil());
            else same_value(tuple[0],a);
            /* Verify the installed return result independently of final output. */
            same_value(snapshot[destination],tuple[0]);
        }
        bender_gcroot(values[mode]); bender_gcunroot(bender_wrap_fiber(f));
    }
    assert(sig[0]==sig[1]);
    if (!expected_error) {
        assert(bender_equals(values[0],values[1]));
        assert(call_counts[0]==call_counts[1]);
        assert(!memcmp(saved_calls[0],saved_calls[1],(size_t)call_counts[0]*sizeof(int)));
    }
    for (int s=0;s<vm_snapshot_count;s++) bender_gcunroot(vm_snapshot[s]);
    compare_modes=0;
    bender_gcunroot(values[0]); bender_gcunroot(values[1]); bender_gcunroot(root);
    bender_gcunroot(a); bender_gcunroot(b);
}
/* Public ABI retains eager caller saved-PC advancement; only trampoline uses
 * the deferred internal primitive. Refusals leave every caller/callee slot. */
static void public_pop_case(int nil_return) {
    set_native(1);
    Bender root=bender_wrap_table(bender_table(0)); bender_gcroot(root);
    BenderFiber *f=wrapper_fiber(bender_wrap_function(functions[nil_return]),
                               bender_wrap_number(2),bender_wrap_number(3),root);
    BenderStackFrame *caller=bender_fiber_frame(f);
    caller->pc=functions[3]->def->bytecode+call_pc;
    f->stackstart=f->stacktop;
    bender_fiber_push2(f,bender_wrap_number(2),bender_wrap_number(3));
    assert(!bender_fiber_funcframe(f,functions[nil_return]));
    BenderStackFrame *callee=bender_fiber_frame(f);
    callee->flags &= ~BENDER_STACKFRAME_ENTRANCE;
    int ret=-1; BenderFuncDef *d=callee->func->def;
    for (int pc=0;pc<d->bytecode_length;pc++)
        if ((d->bytecode[pc]&0xFF)==JOP_RETURN || (d->bytecode[pc]&0xFF)==JOP_RETURN_NIL) ret=pc;
    assert(ret>=0); uint32_t *pc=d->bytecode+ret;
    uint32_t word=*pc;
    if ((word&0xFF)==JOP_RETURN) (f->data+f->frame)[(word>>8)&0xFFFFFF]=bender_wrap_number(5);
    int frame=f->frame,top=f->stacktop,start=f->stackstart;
    Bender before[64]; assert(d->slotcount<=64);
    memcpy(before,f->data+f->frame,(size_t)d->slotcount*sizeof(Bender));
    int continuation=bender_vm.native_continuation;
    bender_vm.native_continuation=0;
    assert(!bender_native_ret_pop(f,&pc));
    assert(f->frame==frame && f->stacktop==top && f->stackstart==start && pc==d->bytecode+ret);
    assert(!memcmp(before,f->data+f->frame,(size_t)d->slotcount*sizeof(Bender)));
    bender_vm.native_continuation=continuation;
    assert(bender_native_ret_pop(f,&pc));
    assert(pc==functions[3]->def->bytecode+call_pc+1);
    assert(bender_fiber_frame(f)->pc==pc);
    same_value((f->data+f->frame)[destination],nil_return ? bender_wrap_nil() : bender_wrap_number(5));
    bender_gcunroot(bender_wrap_fiber(f)); bender_gcunroot(root);
}
static void chain_case(void) {
    Bender output[2];
    for (int mode=0;mode<2;mode++) {
        set_native(mode); Bender args[]={bender_wrap_function(functions[4]),bender_wrap_integer(70),bender_wrap_nil()};
        BenderFiber *f=bender_fiber(functions[4],128,3,args); assert(f); bender_gcroot(bender_wrap_fiber(f));
        uint64_t before=bender_vm.native_returns;
        assert(bender_continue(f,bender_wrap_nil(),output+mode)==BENDER_SIGNAL_OK);
        same_value(output[mode],bender_wrap_integer(70));
        if (mode) assert(bender_vm.native_returns>before);
        bender_gcunroot(bender_wrap_fiber(f));
    }
    same_value(output[0],output[1]);
}
int main(int argc,char **argv) {
    assert(argc==2); bender_init(); bender_vm.quantum=0;
    observer_type.name="test/native-return-gc-observer"; observer_type.gc=observer_finalize;
    env=bender_core_env(NULL); bender_gcroot(bender_wrap_table(env));
    char *source=read_source(argv[1]); assert(!bender_dostring(env,source,"native-return-gc.ben",NULL));
    for (int k=0;k<5;k++) functions[k]=lookup(names[k]);
    discover_call(); bender_vm.native_continuation=1;
    for (int q=0;q<=2;q++) {
        wrapper_case(0,bender_wrap_number(2),bender_wrap_number(3),0,q,0);
        wrapper_case(1,bender_wrap_number(2),bender_wrap_number(3),0,q,0);
    }
    wrapper_case(0,bender_wrap_number(2),bender_wrap_number(3),0,0,1);
    Bender returned_root=bender_wrap_table(bender_table(0)); bender_gcroot(returned_root);
    wrapper_case(2,returned_root,bender_wrap_number(3),0,0,0); bender_gcunroot(returned_root);
    wrapper_case(0,bender_cstringv("not numeric"),bender_wrap_number(3),1,0,0);
    public_pop_case(0); public_pop_case(1); chain_case();
    /* Normal callgraph publication, not only explicit test descriptor wiring. */
    set_native(0); native_init(env); run_native=1;
    for (int k=0;k<5;k++) {
        if (!functions[k]->def->native_code) (void)bender_native_try_attach(functions[k]->def);
        assert(functions[k]->def->native_code);
    }
    BenderFunction *run=lookup("return-gc-source-caller");
    BenderFiber *f=bender_fiber(run,128,0,NULL); assert(f); bender_gcroot(bender_wrap_fiber(f));
    Bender out; watching=1;
    assert(bender_continue(f,bender_wrap_nil(),&out)==BENDER_SIGNAL_OK); watching=0;
    bender_gcunroot(bender_wrap_fiber(f));
    assert(events[0][0]==events[0][1] && events[1][0]==events[1][1]);
    assert(events[0][0]>0 && events[1][0]>0);
    assert(direct_events[0]==direct_events[1]);
    assert((direct_events[0]>0)==(getenv("BENDER_NATIVE_NO_DIRECT_EDGE")==NULL));
    printf("return GC saved-CALL snapshots VM=%d native=%d direct=%d finalizer-before/after parity passed\n",
           events[0][0],events[1][0],direct_events[0]);
    bender_gcunroot(bender_wrap_table(env)); free(source); bender_deinit(); return 0;
}

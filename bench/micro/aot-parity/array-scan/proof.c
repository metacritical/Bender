/* AI-authored untimed differential: compare the entire observable sort array,
 * active frames and original PC at each park, across separately linked arms. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
static unsigned scan_windows;
void scan_window_probe(void) { scan_windows++; }
static void value(Bender x) {
    BenderType t = bender_type(x);
    printf(" %d", (int)t);
    if (t == BENDER_NUMBER) printf(":%016" PRIx64, bender_u64(x));
    if (t == BENDER_BOOLEAN) printf(":%d", (int)bender_unwrap_boolean(x));
    if (t == BENDER_STRING) printf(":%s", bender_unwrap_string(x));
}

int scan_proof(BenderTable *env) {
    static const int quanta[]={2,3,4,5,6,7,8,9,10,11,129,144,145,146,201,260};
    int credit_proof=getenv("SCAN_CREDIT_PROOF")!=NULL;
    if (getenv("SCAN_VM_ORACLE")) assert(bender_native_registry_count() == 0);
    for (int which = 0; which < 2; which++) {
        Bender v = bender_table_get(env, bender_ckeywordv(which ? "scan-sort" : "scan-prefix"));
        assert(bender_checktype(v, BENDER_FUNCTION));
        BenderFunction *fn = bender_unwrap_function(v);
        if (getenv("SCAN_VM_ORACLE")) assert(!fn->def->native_code);
        for (int qi = 0; qi < (credit_proof?16:10); qi++) for (int mode = 0; mode < (which ? 2 : 7); mode++) {
            int q=quanta[qi], n=qi>=10?180:16, edge=qi>=10?30:4;
            BenderArray *a = bender_array(n);
            Bender arr = bender_wrap_array(a);
            bender_gcroot(arr);
            for (int i = 0; i < n; i++) bender_array_push(a, bender_wrap_number(
                which ? ((i * (mode ? 6 : 3)) % 11) : (i == n-1 && !mode ? 2 : -0.5)));
            if (!which && mode == 2) a->data[edge+2] = bender_wrap_keyword(bender_ckeyword("x"));
            if (!which && mode == 3) a->data[edge] = bender_wrap_number(-0.0);
            if (!which && mode == 4) a->data[edge] = bender_wrap_number(INFINITY);
            if (!which && mode == 5) a->data[edge] = bender_wrap_number(NAN);
            Bender args[] = {arr,bender_wrap_number(which ? 0 : 1),bender_wrap_number(n-1)};
            BenderFiber *f = bender_fiber(fn, 64, which ? 3 : 2, args);
            bender_gcroot(bender_wrap_fiber(f));
            printf("case %d %d %d\n", which, q, mode);
            for (int resume = 0;; resume++) {
                assert(resume < 1000);
                Bender result;
                bender_vm.quantum = 1;
                bender_vm.quantum_inherit = q;
                BenderSignal sig = bender_continue(f, bender_wrap_nil(), &result);
                printf("signal %d remaining %d", sig, bender_vm.quantum_remaining);
                if (sig == BENDER_SIGNAL_INTERRUPT) {
                    printf(" flags %u top %d start %d", (unsigned)f->flags, f->stacktop, f->stackstart);
                    for (int i = f->frame; i;) {
                        BenderStackFrame *fr = bender_stack_frame(f->data + i);
                        assert(fr->func == fn);
                        printf(" frame %d pc %td flags %d", i, fr->pc - fn->def->bytecode, fr->flags);
                        for (int j = 0; j < fn->def->slotcount; j++) value(f->data[i+j]);
                        i = fr->prevframe;
                    }
                    for (int j = f->stackstart; j < f->stacktop; j++) value(f->data[j]);
                } else value(result);
                for (int j = 0; j < a->count; j++) value(a->data[j]);
                puts("");
                if (sig != BENDER_SIGNAL_INTERRUPT) break;
                if (!which && mode == 6 && resume == 0) {
                    /* Replace backing storage and change the answer while parked. */
                    for (int j = 0; j < 40; j++) bender_array_push(a,bender_wrap_number(2));
                    a->data[5] = bender_wrap_number(3);
                    bender_collect();
                }
            }
            bender_gcunroot(bender_wrap_fiber(f));
            bender_gcunroot(arr);
        }
    }
    Bender args[] = {bender_wrap_array(bender_array(600)), bender_wrap_number(1.0)};
    bender_gcroot(args[0]);
    for (int i = 0; i < 600; ++i)
        bender_array_push(bender_unwrap_array(args[0]), bender_wrap_number(i == 599 ? 2.0 : -0.5));
    BenderFunction *fn = bender_unwrap_function(bender_table_get(env, bender_ckeywordv("scan-prefix")));
    BenderFiber *worker = bender_fiber(fn,64,2,args);
    bender_gcroot(bender_wrap_fiber(worker));
    fn = bender_unwrap_function(bender_table_get(env, bender_ckeywordv("scan-peer")));
    Bender inputs[] = {bender_wrap_fiber(worker), args[0]};
    BenderFiber *peer = bender_fiber(fn,64,2,inputs);
    bender_gcroot(bender_wrap_fiber(peer));
    bender_vm.quantum = 1;
    bender_vm.quantum_inherit = 0;
    bender_schedule(worker,bender_wrap_nil());
    bender_schedule(peer,bender_wrap_nil());
    bender_loop();
    assert(bender_fiber_status(peer) == BENDER_STATUS_DEAD && bender_fiber_status(worker) == BENDER_STATUS_DEAD);
    assert(bender_equals(worker->last_value,bender_wrap_number(300)));
    printf("peer observed pc %d, worker returned 300\n", bender_unwrap_integer(peer->last_value));
    bender_gcunroot(bender_wrap_fiber(peer));
    bender_gcunroot(bender_wrap_fiber(worker));
    bender_gcunroot(args[0]);
    if (getenv("SCAN_EXPECT_WINDOW")) {
        assert(scan_windows>0);
        fprintf(stderr,"scan credit windows: %u\n",scan_windows);
    } else assert(!scan_windows);
    return 0;
}

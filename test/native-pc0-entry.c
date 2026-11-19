/* AI-authored differential executor test. The runtime stays unchanged; only
 * these generated test translation units substitute a deterministic poll. */
#include "bender.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int poll_count, poll_trip, mutation;
static Bender limit;
static int fast_entries, resume_entries;
static int test_poll(int c) {
    if (!c) return 0;
    ++poll_count;
    if (mutation && poll_count == 1) limit = bender_wrap_number(3);
    return poll_trip && poll_count == poll_trip;
}
#define bender_native_poll test_poll
#define BENDER_NATIVE_PC0_HOOK() (++fast_entries)
#define BENDER_NATIVE_RESUME_HOOK() (++resume_entries)
#include PC0_GENERIC_C
#include PC0_SPLIT_C
#undef bender_native_poll

typedef struct { Bender header[BENDER_FRAME_SIZE]; Bender slots[32]; } Stack;
typedef struct { Stack stack; int pc, result, polls; uint64_t stats[6]; } Outcome;
static BenderFuncDef def;
static BenderFunction *fn;
static BenderFuncEnv env;
static void stats(int id, uint64_t out[6]) {
    if (id == 0) {
        out[0]=nx_810_entries; out[1]=nx_810_edges; out[2]=nx_810_fallbacks;
        out[3]=nx_810_ops; out[4]=nx_810_vmexits; out[5]=nx_810_conts;
    } else if (id == 1) {
        out[0]=nx_811_entries; out[1]=nx_811_edges; out[2]=nx_811_fallbacks;
        out[3]=nx_811_ops; out[4]=nx_811_vmexits; out[5]=nx_811_conts;
    } else if (id == 2) {
        out[0]=nx_800_entries; out[1]=nx_800_edges; out[2]=nx_800_fallbacks;
        out[3]=nx_800_ops; out[4]=nx_800_vmexits; out[5]=nx_800_conts;
    } else {
        out[0]=nx_801_entries; out[1]=nx_801_edges; out[2]=nx_801_fallbacks;
        out[3]=nx_801_ops; out[4]=nx_801_vmexits; out[5]=nx_801_conts;
    }
}
static Outcome execute(int split, int capture, int pc0, Bender a, Bender b, int trip, int badenv, int badlimit, int change) {
    Outcome o = {0}; BenderFiber fiber = {0};
    const BenderNativeCode *code = capture ? &nx_801_code : &nx_800_code;
    def.bytecode=(uint32_t *)code->words; def.environments_length=1;
    ((BenderStackFrame *)o.stack.header)->func=fn;
    for (int k=0;k<32;k++) o.stack.slots[k]=bender_wrap_number(k+1);
    o.stack.slots[0]=a; o.stack.slots[1]=b;
    limit=badlimit ? bender_wrap_nil() : bender_wrap_number(50);
    env.length=badenv ? 0 : 1;
    fiber.data=(Bender *)&o.stack; fiber.frame=BENDER_FRAME_SIZE;
    uint32_t *pc=def.bytecode+pc0;
    poll_count=0; poll_trip=trip; mutation=change;
    uint64_t before[6]; stats((split?0:2)+capture,before);
    o.result = split ? (capture ? nx_811(&fiber,&def,&pc) : nx_810(&fiber,&def,&pc)) :
                       (capture ? nx_801(&fiber,&def,&pc) : nx_800(&fiber,&def,&pc));
    o.pc=(int)(pc-def.bytecode); o.polls=poll_count;
    stats((split?0:2)+capture,o.stats);
    for(int k=0;k<6;k++) o.stats[k]-=before[k];
    return o;
}
static void pair(int capture, int pc, Bender a, Bender b, int trip, int badenv, int badlimit, int change) {
    Outcome x=execute(0,capture,pc,a,b,trip,badenv,badlimit,change);
    Outcome y=execute(1,capture,pc,a,b,trip,badenv,badlimit,change);
    assert(x.result==y.result && x.pc==y.pc && x.polls==y.polls);
    assert(!memcmp(x.stack.slots,y.stack.slots,sizeof x.stack.slots));
    assert(!memcmp(x.stats,y.stats,sizeof x.stats));
}
int main(void) {
    assert(!bender_init());
    fn=calloc(1,sizeof(BenderFunction)+sizeof(BenderFuncEnv *)); assert(fn);
    fn->def=&def; fn->envs[0]=&env; env.offset=0; env.as.values=&limit;
    Bender values[]={bender_wrap_number(0),bender_wrap_number(16),bender_wrap_number(-1),
      bender_wrap_number(-0.0),bender_wrap_number(INFINITY),bender_wrap_number(NAN),bender_wrap_nil()};
    int checks=0;
    for (int capture=0;capture<2;capture++) {
        int length=capture?nx_801_code.length:nx_800_code.length;
        /* PC0 and every arbitrary-PC entry; the one-shot interrupt guarantees
         * synthetic interior states cannot run indefinitely. */
        for(int pc=0;pc<length;pc++) for(int trip=1;trip<=3;trip++) {
            pair(capture,pc,bender_wrap_number(16),bender_wrap_number(0.25),trip,0,0,0); checks++;
        }
        for(int k=0;k<7;k++) {
            /* infinity as loop limit uses a one-shot poll. */
            pair(capture,0,values[k],bender_wrap_number(0.25),1,0,0,0); checks++;
            pair(capture,0,bender_wrap_number(16),values[k],1,0,0,0); checks++;
        }
    }
    pair(1,0,bender_wrap_number(0),bender_wrap_number(0),0,1,0,0); checks++;
    pair(1,0,bender_wrap_number(0),bender_wrap_number(0),0,0,1,0); checks++;
    pair(1,0,bender_wrap_number(0),bender_wrap_number(0),0,0,0,1); checks++;
    assert(fast_entries>0 && resume_entries>0);
    printf("PC0 differential passed checks=%d fast=%d resume=%d slots/PC/polls/telemetry exact\n",checks,fast_entries,resume_entries);
    free(fn); bender_deinit(); return 0;
}

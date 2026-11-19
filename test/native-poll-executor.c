/* AI-authored real-runtime poll differential. Both descriptors execute ordinary
 * source; no mock replaces the actual poll decision in this harness. */
#include "state.h"
#include <bender-native-poll.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include POLL_CONTROL_C
#ifdef POLL_FORCE_REJECT
static int forced_calls;
static int forced_view(uint32_t version,uint32_t size,BenderNativePollView *out) {
    BenderNativePollView zero={0};
    /* Verify the exact generated caller initializes ALL fields before call. */
    assert(!memcmp(out,&zero,sizeof zero));
    ++forced_calls;
#if POLL_FORCE_REJECT == 1
    /* Actual accessor rejects mismatched version without touching storage. */
    assert(!bender_native_poll_view(version+1,size,out));
#elif POLL_FORCE_REJECT == 2
    /* Actual accessor rejects wrong size without touching storage. */
    assert(!bender_native_poll_view(version,size-1,out));
#else
    /* Alternate incompatible implementation may write poison on rejection.
     * Generated caller must honor status and disable its view regardless. */
    out->auto_suspend=(volatile BenderAtomicInt *)(uintptr_t)1;
    out->quantum=(volatile int32_t *)(uintptr_t)1;
    out->remaining=(volatile int32_t *)(uintptr_t)1;
#endif
    return 0;
}
#define bender_native_poll_view forced_view
#endif
#include POLL_VISIBLE_C
#ifdef POLL_FORCE_REJECT
#undef bender_native_poll_view
#endif

typedef struct {Bender header[BENDER_FRAME_SIZE];Bender slots[11];} Stack;
typedef struct {Bender slots[11];int result,pc,remaining;uint64_t stats[6];} Outcome;
static BenderFuncDef def;static BenderFunction *fn;static BenderFuncEnv env;static Bender limit;
#define GET(ID) out[0]=nx_##ID##_entries;out[1]=nx_##ID##_edges;out[2]=nx_##ID##_fallbacks;out[3]=nx_##ID##_ops;out[4]=nx_##ID##_vmexits;out[5]=nx_##ID##_conts
static void stats(int visible,int capture,uint64_t out[6]) {
 if(visible) {if(capture){GET(811);}else{GET(810);}}
 else {if(capture){GET(801);}else{GET(800);}}
}
static Outcome execute(int visible,int capture,int pc0,int suspend,int quantum,int remaining,Bender a,Bender b) {
 Stack stack={0};BenderFiber f={0};Outcome o={0};
 const BenderNativeCode *code=capture?&nx_801_code:&nx_800_code;
 def.bytecode=(uint32_t *)code->words;def.environments_length=1;
 ((BenderStackFrame *)stack.header)->func=fn;
 for(int k=0;k<11;k++)stack.slots[k]=bender_wrap_number(k+1);
 stack.slots[0]=a;stack.slots[1]=b;limit=bender_wrap_number(50);
 f.data=(Bender *)&stack;f.frame=BENDER_FRAME_SIZE;env.offset=0;env.length=1;env.as.values=&limit;
 uint32_t *pc=def.bytecode+pc0;uint64_t before[6];stats(visible,capture,before);
 bender_vm.auto_suspend=suspend;bender_vm.quantum=quantum;bender_vm.quantum_remaining=remaining;
 o.result=visible?(capture?nx_811(&f,&def,&pc):nx_810(&f,&def,&pc)):(capture?nx_801(&f,&def,&pc):nx_800(&f,&def,&pc));
 o.pc=(int)(pc-def.bytecode);o.remaining=bender_vm.quantum_remaining;
 memcpy(o.slots,stack.slots,sizeof o.slots);stats(visible,capture,o.stats);for(int k=0;k<6;k++)o.stats[k]-=before[k];
 return o;
}
static void equal(Outcome *a,Outcome *b) {
 assert(a->result==b->result&&a->pc==b->pc&&a->remaining==b->remaining);
 assert(!memcmp(a->stats,b->stats,sizeof a->stats));
 for(int k=0;k<11;k++) {
  assert(bender_type(a->slots[k])==bender_type(b->slots[k]));
  if(bender_checktype(a->slots[k],BENDER_NUMBER)) {double x=bender_unwrap_number(a->slots[k]),y=bender_unwrap_number(b->slots[k]);assert(!memcmp(&x,&y,sizeof x));}
  else assert(bender_equals(a->slots[k],b->slots[k]));
 }
}
int main(void) {
 assert(!bender_init());fn=calloc(1,sizeof(BenderFunction)+sizeof(BenderFuncEnv *));assert(fn);fn->def=&def;fn->envs[0]=&env;
 BenderNativePollView capability; bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION,sizeof capability,&capability);
 int view_supported=capability.auto_suspend!=NULL;
 int checks=0,remainders[]={-1,0,1,2,3,100};
 for(int capture=0;capture<2;capture++) {
  int length=capture?nx_801_code.length:nx_800_code.length;
  for(int pc=0;pc<(view_supported?length:1);pc++)for(int a=0;a<2;a++)for(int k=0;k<6;k++) {
   Outcome x=execute(0,capture,pc,a,1,remainders[k],bender_wrap_number(16),bender_wrap_number(0.25));
   Outcome y=execute(1,capture,pc,a,1,remainders[k],bender_wrap_number(16),bender_wrap_number(0.25));equal(&x,&y);checks++;
  }
  Bender values[]={bender_wrap_nil(),bender_wrap_number(NAN),bender_wrap_number(-1),bender_wrap_number(-0.0)};
  for(int k=0;k<4;k++) {
   Outcome x=execute(0,capture,0,0,1,2,values[k],bender_wrap_number(0));
   Outcome y=execute(1,capture,0,0,1,2,values[k],bender_wrap_number(0));equal(&x,&y);checks++;
  }
  Outcome x=execute(0,capture,0,0,0,-7,bender_wrap_number(16),bender_wrap_number(0.25));
  Outcome y=execute(1,capture,0,0,0,-7,bender_wrap_number(16),bender_wrap_number(0.25));equal(&x,&y);checks++;
 }
#ifdef POLL_FORCE_REJECT
 assert(forced_calls>0);
 printf("forced accessor rejection mode=%d calls=%d ",POLL_FORCE_REJECT,forced_calls);
#endif
 printf("visible executor real-poll slots/PC/counters/remaining passed checks=%d\n",checks);
 free(fn);bender_deinit();return 0;
}

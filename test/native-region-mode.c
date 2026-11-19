/* AI-authored FP-mode refusal check over actual generated certificate clone. */
#include "state.h"
#include <assert.h>
#include <fenv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int optimized;
#define BENDER_NATIVE_MANDEL_HOOK() (++optimized)
#include MODE_GENERIC_C
#include MODE_PROOF_C
static void execute(int proof,int mode,Bender *out,int *pcout) {
 Bender raw[BENDER_FRAME_SIZE+16];memset(raw,0,sizeof raw);
 BenderFuncDef def={0};BenderFuncEnv env={0};BenderFunction *fn=calloc(1,sizeof(BenderFunction)+sizeof(BenderFuncEnv *));assert(fn);
 Bender limit=bender_wrap_number(3);env.length=1;env.as.values=&limit;fn->def=&def;fn->envs[0]=&env;
 Bender *slots=raw+BENDER_FRAME_SIZE;((BenderStackFrame *)raw)->func=fn;
 for(int k=0;k<16;k++)slots[k]=bender_wrap_number(k+1);
 slots[0]=bender_wrap_number(0.25);slots[1]=bender_wrap_number(-0.0);
 def.bytecode=(uint32_t *)nx_801_words;def.environments_length=1;
 BenderFiber f={0};f.data=raw;f.frame=BENDER_FRAME_SIZE;uint32_t *pc=def.bytecode;
 assert(!fesetround(mode));BenderNativeStep result=proof?nx_821(&f,&def,&pc):nx_801(&f,&def,&pc);
 assert(result==BENDER_NATIVE_VM);*pcout=(int)(pc-def.bytecode);memcpy(out,slots,11*sizeof(Bender));free(fn);
}
int main(void) {
 assert(!bender_init());bender_vm.quantum=0;bender_vm.auto_suspend=0;int original=fegetround();
 int modes[]={FE_UPWARD,FE_DOWNWARD,FE_TOWARDZERO};
 for(int k=0;k<3;k++) {Bender a[11],b[11];int x,y;int before=optimized;execute(0,modes[k],a,&x);execute(1,modes[k],b,&y);assert(x==y&&optimized==before);for(int s=0;s<11;s++)assert(bender_equals(a[s],b[s]));}
 assert(!fesetround(original));bender_deinit();puts("non-RN certificate mode refuses to unchanged generic path");return 0;
}

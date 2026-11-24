/* AI-authored shared S4b/v2 native division exact VM/IEEE bit oracle. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include DIVIDE_C
static double number(uint64_t bits){double d;memcpy(&d,&bits,8);return d;}
static uint64_t bits(double d){uint64_t b;memcpy(&b,&d,8);return b;}
int main(int argc, char **argv){
 assert(!bender_init());if (argc > 1 && argv[1][0] == '1') bender_native_s4 |= 4; else bender_native_s4 &= ~4;BenderTable *env=bender_core_env(NULL);bender_gcroot(bender_wrap_table(env));
 const char *forms[]={"(asm {:arity 2 :slotcount 2 :bytecode '[(div 0 0 1) (ret 0) (jmp 0)]})","(asm {:arity 2 :slotcount 2 :bytecode '[(divim 0 0 0) (ret 0) (jmp 0)]})","(asm {:arity 2 :slotcount 2 :bytecode '[(divim 0 0 -1) (ret 0) (jmp 0)]})","(asm {:arity 2 :slotcount 2 :bytecode '[(divim 0 0 -128) (ret 0) (jmp 0)]})","(asm {:arity 2 :slotcount 2 :bytecode '[(divim 0 0 127) (ret 0) (jmp 0)]})"};
 BenderNativeExecutor executors[]={nx_950,nx_951,nx_952,nx_953,nx_954};
 uint64_t cases[]={0,UINT64_C(0x8000000000000000),UINT64_C(0x3ff0000000000000),UINT64_C(0xbff0000000000000),UINT64_C(0x7ff0000000000000),UINT64_C(0xfff0000000000000),UINT64_C(0x7ff8000000000001),UINT64_C(0xfff8000000000022),UINT64_C(1),UINT64_C(0x0010000000000000),UINT64_C(0x7fefffffffffffff)};
 int checks=0;
 for(int op=0;op<5;op++) {Bender v;assert(!bender_dostring(env,forms[op],"divide-bits",&v));BenderFunction *fn=bender_unwrap_function(v);bender_gcroot(v);
  for(unsigned i=0;i<sizeof cases/sizeof *cases;i++)for(unsigned j=0;j<sizeof cases/sizeof *cases;j++){
   Bender args[]={bender_wrap_number(number(cases[i])),bender_wrap_number(number(cases[j]))};Bender expected;assert(bender_pcall(fn,2,args,&expected,NULL)==BENDER_SIGNAL_OK);
   BenderFiber *f=bender_fiber(fn,64,2,args); bender_gcroot(bender_wrap_fiber(f)); Bender *s=f->data+f->frame; uint32_t *pc=fn->def->bytecode;
   assert(executors[op](f,fn->def,&pc)==BENDER_NATIVE_VM);assert(pc==fn->def->bytecode); assert(bits(bender_unwrap_number(s[0]))==bits(bender_unwrap_number(args[0]))); assert(bits(bender_unwrap_number(s[1]))==bits(bender_unwrap_number(args[1]))); bender_fiber_frame(f)->pc=pc; f->flags |= BENDER_FIBER_RESUME_NO_USEVAL | BENDER_FIBER_RESUME_NO_SKIP; Bender actual; assert(bender_continue(f,bender_wrap_nil(),&actual)==BENDER_SIGNAL_OK); bender_gcunroot(bender_wrap_fiber(f)); if(bits(bender_unwrap_number(expected))!=bits(bender_unwrap_number(actual))){fprintf(stderr,"op%d i%u j%u left=%016" PRIx64 " right=%016" PRIx64 " vm=%016" PRIx64 " native=%016" PRIx64 "\n",op,i,j,cases[i],cases[j],bits(bender_unwrap_number(expected)),bits(bender_unwrap_number(actual)));abort();}checks++;
  }bender_gcunroot(v);
 }
 printf("legacy division VM exits and exact bits checks=%d passed\n",checks);bender_deinit();return 0;
}

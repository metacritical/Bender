/* AI-authored untimed, tiny 16x16 PBM parity probe over an emitted executor.
 * Uses telemetry-off and a probe-local aligned relaxed-load shim; no VM edits.
 */
#include <bender.h>
#include "state.h"
#include <bender-native-poll.h>
#include <assert.h>
#include <math.h>
#include <fenv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "libtcc.h"
extern const BenderNativeCode *jit_probe_descriptor(void);
static int probe_isnand(double x) { return isnan(x); }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000.0+t.tv_nsec/1e6; }
int main(int argc,char **argv) {
 assert(!bender_init()); bender_vm.quantum=0; bender_vm.quantum_remaining=0; bender_vm.auto_suspend=0;
 FILE *fp=fopen(argv[1],"rb"); assert(fp);fseek(fp,0,SEEK_END);long n=ftell(fp);rewind(fp);char *c=calloc(n+1,1);assert(fread(c,1,n,fp)==(size_t)n);fclose(fp);
 TCCState *s=tcc_new();tcc_set_lib_path(s,argv[2]);tcc_set_options(s,"-nostdlib -Wl,-nostdlib");
 tcc_add_include_path(s,"/tmp/jit-probe/shim");tcc_add_include_path(s,"build");tcc_add_include_path(s,"src/include");tcc_add_sysinclude_path(s,argv[3]);
 tcc_define_symbol(s,"BENDER_NATIVE_TELEMETRY","0");tcc_define_symbol(s,"BENDER_THREAD_LOCAL","");tcc_set_output_type(s,TCC_OUTPUT_MEMORY);
 tcc_add_symbol(s,"bender_env_valid",bender_env_valid);tcc_add_symbol(s,"bender_native_poll",bender_native_poll);tcc_add_symbol(s,"bender_native_poll_view",bender_native_poll_view);
 tcc_add_symbol(s,"fegetround",fegetround);tcc_add_symbol(s,"memmove",memmove);tcc_add_symbol(s,"memcpy",memcpy);tcc_add_symbol(s,"memset",memset);tcc_add_symbol(s,"__isnand",probe_isnand);
 double start=now();int r=tcc_compile_string(s,c);double compile=now()-start;assert(!r);
 start=now();r=tcc_relocate(s);double relocate=now()-start;if(r){fprintf(stderr,"relocation failed\n");return 2;}
 const BenderNativeCode *(*get)(void)=(const BenderNativeCode *(*)(void))tcc_get_symbol(s,"jit_probe_descriptor");assert(get);
 const BenderNativeCode *arms[]={jit_probe_descriptor(),get()};
 fprintf(stderr,"compile_ms=%.3f relocate_ms=%.3f\n",compile,relocate);
 for(int arm=0;arm<2;arm++) {
  const BenderNativeCode *code=arms[arm];BenderFuncDef def={0};def.bytecode=(uint32_t *)code->words;def.environments_length=1;
  BenderFunction *fn=calloc(1,sizeof(BenderFunction)+sizeof(BenderFuncEnv *));fn->def=&def;BenderFuncEnv env={0};Bender limit=bender_wrap_number(50);env.as.values=&limit;env.length=1;fn->envs[0]=&env;
  unsigned char bitmap[32]={0};
  for(int y=0;y<16;y++)for(int x=0;x<16;x++) {
   struct {Bender header[BENDER_FRAME_SIZE];Bender slots[11];} stack={0};BenderFiber f={0};((BenderStackFrame *)stack.header)->func=fn;
   f.data=(Bender *)&stack;f.frame=BENDER_FRAME_SIZE;stack.slots[0]=bender_wrap_number(2.0*x/16-1.5);stack.slots[1]=bender_wrap_number(2.0*y/16-1.0);
   uint32_t *pc=def.bytecode;assert(code->execute(&f,&def,&pc)==BENDER_NATIVE_VM);assert(pc==def.bytecode+22);
   if(bender_unwrap_number(stack.slots[4])==50) bitmap[y*2+x/8]|=(128>>(x%8));
  }
  char path[128];snprintf(path,sizeof path,"/tmp/jit-probe/%s.pbm",arm?"tcc":"clang");FILE *out=fopen(path,"wb");fprintf(out,"P4\n16 16\n");fwrite(bitmap,1,32,out);fclose(out);free(fn);
 }
 tcc_delete(s);free(c);bender_deinit();return 0;
}

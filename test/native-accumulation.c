/* AI-authored generic/resident reduction state oracle on original descriptors. */
#include <bender.h>
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int polls,trip;static int test_poll(int condition){assert(condition);return ++polls==trip;}
#define bender_native_poll test_poll
#include ACC_GENERIC_C
#include ACC_RESIDENT_C
#undef bender_native_poll
static int checks;
static int equal(Bender a,Bender b) {
 if(bender_type(a)!=bender_type(b))return 0;
 if(bender_checktype(a,BENDER_NUMBER)){double x=bender_unwrap_number(a),y=bender_unwrap_number(b);return !memcmp(&x,&y,sizeof x);}return bender_equals(a,b);
}
static void pair(int extra,int pc0,Bender n,Bender scale,int ordinal) {
 Bender raw[2][BENDER_FRAME_SIZE+16];memset(raw,0,sizeof raw);BenderFuncDef d={0};BenderFunction *fn=calloc(1,sizeof(BenderFunction));assert(fn);fn->def=&d;
 d.bytecode=(uint32_t *)(extra?nx_901_words:nx_900_words);d.slotcount=extra?8:7;
 int kinds[2],pcs[2],counts[2];
 for(int arm=0;arm<2;arm++) {
  Bender *s=raw[arm]+BENDER_FRAME_SIZE;((BenderStackFrame *)raw[arm])->func=fn;
  for(int k=0;k<16;k++)s[k]=bender_wrap_number(k+.25);s[0]=n;s[1]=scale;
  BenderFiber f={0};f.data=raw[arm];f.frame=BENDER_FRAME_SIZE;uint32_t *pc=d.bytecode+pc0;polls=0;trip=ordinal;
  kinds[arm]=arm?(extra?nx_911(&f,&d,&pc):nx_910(&f,&d,&pc)):(extra?nx_901(&f,&d,&pc):nx_900(&f,&d,&pc));
  pcs[arm]=(int)(pc-d.bytecode);counts[arm]=polls;
 }
 assert(kinds[0]==kinds[1]&&pcs[0]==pcs[1]&&counts[0]==counts[1]);
 for(int k=0;k<16;k++)assert(equal(raw[0][BENDER_FRAME_SIZE+k],raw[1][BENDER_FRAME_SIZE+k]));
 free(fn);checks++;
}
int main(void) {
 assert(!bender_init());double ns[]={0,0.5,1,3.5,16,-1,INFINITY,NAN};double scales[]={0,-0.0,.25,-2,2,nextafter(2,INFINITY),INFINITY,NAN};
 for(int extra=0;extra<2;extra++) {
  for(int n=0;n<8;n++)for(int s=0;s<8;s++)for(int p=1;p<=5;p++)pair(extra,0,bender_wrap_number(ns[n]),bender_wrap_number(scales[s]),p);
  for(int p=1;p<=16;p++)pair(extra,0,bender_wrap_number(16),bender_wrap_number(.25),p);
  int length=extra?nx_901_code.length:nx_900_code.length;for(int pc=1;pc<length;pc++)pair(extra,pc,bender_wrap_number(16),bender_wrap_number(.25),2);
  pair(extra,0,bender_wrap_nil(),bender_wrap_number(.25),2);pair(extra,0,bender_wrap_number(16),bender_wrap_nil(),2);
 }
 printf("ordinary additive reduction exact slot/exit/poll cases=%d passed\n",checks);bender_deinit();return 0;
}

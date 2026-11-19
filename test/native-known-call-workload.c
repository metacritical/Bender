/* AI-authored no-clock driver of unchanged preexisting residual-direct loop.
 * Counters are printed separately; full stdout/result bits must match. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include KNOWN_NATIVE_C
static BenderFunction *lookup(BenderTable *env,const char *name) {Bender v;assert(bender_resolve(env,bender_csymbol(name),&v));return bender_unwrap_function(v);}
int main(int argc,char **argv) {
 assert(argc==4);int n=atoi(argv[2]),reps=atoi(argv[3]);assert(n>0&&n<=1000000&&reps>0&&reps<=10000);
 assert(!bender_init());assert(!bender_vm.profile_table);bender_vm.quantum=0;
 BenderTable *env=bender_core_env(NULL);bender_gcroot(bender_wrap_table(env));
 FILE *fp=fopen(argv[1],"rb");assert(fp);fseek(fp,0,SEEK_END);long bytes=ftell(fp);rewind(fp);char *source=malloc((size_t)bytes+1);assert(source);assert(fread(source,1,(size_t)bytes,fp)==(size_t)bytes);fclose(fp);source[bytes]=0;
 assert(!bender_dostring(env,source,argv[1],NULL));free(source);native_init(env);
 BenderFunction *caller=lookup(env,"residual-direct"),*leaf=lookup(env,"residual-add");
 bender_gcroot(bender_wrap_function(caller));bender_gcroot(bender_wrap_function(leaf));
 assert(bender_native_register(leaf,&nx_1_code));assert(bender_native_register(caller,&nx_6_code));
 Bender args[]={bender_wrap_function(leaf),bender_wrap_number(2.25),bender_wrap_number(.5),bender_wrap_integer(n)};
 BenderFiber *fiber=bender_fiber(caller,128,4,args);bender_gcroot(bender_wrap_fiber(fiber));
 double expected=(double)n*n+4.75*n,total=0;uint64_t known=bender_native_stat(BENDER_NATIVE_STAT_KNOWN_CALLS),calls=bender_native_stat(BENDER_NATIVE_STAT_INTERP_CALLS),cont=bender_native_stat(BENDER_NATIVE_STAT_CONTINUATIONS);
 for(int k=0;k<reps;k++) {assert(bender_fiber_reset(fiber,caller,4,args)==fiber);Bender result;assert(bender_continue(fiber,bender_wrap_nil(),&result)==BENDER_SIGNAL_OK);assert(bender_checktype(result,BENDER_NUMBER));double value=bender_unwrap_number(result);assert(!memcmp(&value,&expected,sizeof value));total+=value;}
 assert(total==expected*reps);uint64_t result_bits;memcpy(&result_bits,&total,sizeof total);
 printf("residual-direct n=%d reps=%d checksum_bits=%016" PRIx64 "\n",n,reps,result_bits);
 fprintf(stderr,"known-call-work known=%" PRIu64 " interpreted=%" PRIu64 " continuations=%" PRIu64 " expected=%" PRIu64 "\n",bender_native_stat(BENDER_NATIVE_STAT_KNOWN_CALLS)-known,bender_native_stat(BENDER_NATIVE_STAT_INTERP_CALLS)-calls,bender_native_stat(BENDER_NATIVE_STAT_CONTINUATIONS)-cont,(uint64_t)n*reps);
 bender_deinit();return 0;
}

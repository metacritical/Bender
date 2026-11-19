/* AI-authored no-clock existing reduction workload and region activation. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint64_t region_visits,pc0_entries,resume_entries;
#ifdef ACC_PROBE
#define BENDER_NATIVE_MANDEL_HOOK() (++region_visits)
#define BENDER_NATIVE_PC0_HOOK() (++pc0_entries)
#define BENDER_NATIVE_RESUME_HOOK() (++resume_entries)
#endif
#include ACC_NATIVE_C
int main(int argc,char **argv) {
 assert(argc==5);int n=atoi(argv[2]),reps=atoi(argv[3]),extra=atoi(argv[4]);assert(n>0&&n<=1000000&&reps>0&&extra>=0&&extra<=1);
 assert(!bender_init());bender_vm.quantum=0;BenderTable *env=bender_core_env(NULL);bender_gcroot(bender_wrap_table(env));
 FILE *fp=fopen(argv[1],"rb");assert(fp);fseek(fp,0,SEEK_END);long size=ftell(fp);rewind(fp);char *s=malloc((size_t)size+1);assert(s);assert(fread(s,1,(size_t)size,fp)==(size_t)size);s[size]=0;fclose(fp);assert(!bender_dostring(env,s,argv[1],NULL));free(s);
 Bender v;assert(bender_resolve(env,bender_csymbol(extra?"branch-extra":"branch-weighted"),&v));BenderFunction *function=bender_unwrap_function(v);bender_gcroot(v);
 assert(bender_native_register(function,extra?&nx_901_code:&nx_900_code));
 Bender args[]={bender_wrap_integer(n),bender_wrap_number(.25)};BenderFiber *fiber=bender_fiber(function,128,2,args);bender_gcroot(bender_wrap_fiber(fiber));
 double expected=0;for(int i=0;i<n;i++)expected+=(i<3?1:-1)*(double)i*(extra?1.25:.25);
 double checksum=0;for(int k=0;k<reps;k++){assert(bender_fiber_reset(fiber,function,2,args)==fiber);Bender result;assert(bender_continue(fiber,bender_wrap_nil(),&result)==BENDER_SIGNAL_OK);assert(bender_unwrap_number(result)==expected);checksum+=expected;}
 uint64_t bits;memcpy(&bits,&checksum,sizeof bits);printf("additive extra=%d n=%d reps=%d checksum=%016" PRIx64 "\n",extra,n,reps,bits);
 fprintf(stderr,"ACC_ACTIVATION pc0=%" PRIu64 " resumes=%" PRIu64 " region=%" PRIu64 "\n",pc0_entries,resume_entries,region_visits);bender_deinit();return 0;
}

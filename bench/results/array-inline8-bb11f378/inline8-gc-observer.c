/* AI-authored disposable native-off collector-entry observer. No allocations
 * or control-flow changes inside hooks. Entry categories overlap on fallback;
 * counts not interpreted as distinct collections or work saved. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/resource.h>
static uint64_t gc_major_entry,gc_minor_entry,gc_fiber_entry,gc_process_entry;
#include INLINE8_GC_AMALGAMATION
static void dump_gc(void){struct rusage u;getrusage(RUSAGE_SELF,&u);fprintf(stderr,"INLINE8_GC_ENTRIES major_body=%llu global_minor_body=%llu fiber_api=%llu process_api=%llu rss_highwater_platform=%ld native_compiled=0\n",(unsigned long long)gc_major_entry,(unsigned long long)gc_minor_entry,(unsigned long long)gc_fiber_entry,(unsigned long long)gc_process_entry,u.ru_maxrss);}
#define main gc_original_main
#include "../src/mainclient/shell.c"
#undef main
int main(int argc,char **argv){atexit(dump_gc);return gc_original_main(argc,argv);}

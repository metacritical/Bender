/* AI-authored bounded disposable request/GC/slab witness; single VM, no timing.
 * Instrumented generated source sets count scope ONLY around actual array
 * payload allocation/free expressions. No pointer registry or allocator policy. */
#include "../src/core/bender-features.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/resource.h>
static int request_scope;
static uint64_t malloc_calls,realloc_calls,free_calls,malloc_bytes,realloc_bytes;
static uint64_t array_births,array_gc_bytes,make_array_success,make_array_n8,inline_births,spills;
static uint64_t last_major,last_minor,last_fiber,last_process,last_pressure;
static size_t peak_pages,peak_live_slots,peak_slot_bytes,peak_arena_resident;
static void *measure_malloc(size_t n){void *p=malloc(n);if(request_scope){malloc_calls++;malloc_bytes+=n;}return p;}
static void *measure_realloc(void *p,size_t n){void *q=realloc(p,n);if(request_scope){realloc_calls++;realloc_bytes+=n;}return q;}
static void measure_free(void *p){if(request_scope && p)free_calls++;free(p);}
static void sample_state(void);
static void completed_array(int n,int is_inline);
#define bender_malloc(N) measure_malloc(N)
#define bender_realloc(P,N) measure_realloc((P),(N))
#define bender_free(P) measure_free(P)
#include INLINE8_MEASURE_AMALGAMATION
static void sample_state(void){
 last_major=bender_vm.work_gc_major;last_minor=bender_vm.work_gc_minor;last_fiber=bender_vm.work_gc_fiber_minor;last_process=bender_vm.work_gc_process_minor;last_pressure=bender_vm.next_collection;
 BenderSlabState *ss=(BenderSlabState *)bender_vm.slab_state;size_t pages=0,live=0,bytes=0;
 if(ss)for(int c=0;c<BENDER_SLAB_NCLASSES;c++)for(BenderSlabPage *p=ss->pages[c];p;p=p->next){pages++;live+=p->live;bytes+=(size_t)p->live*bender_slab_classes[c];}
 if(pages>peak_pages)peak_pages=pages;if(live>peak_live_slots)peak_live_slots=live;if(bytes>peak_slot_bytes)peak_slot_bytes=bytes;
 BenderGcArenaStats arena;bender_gc_arena_stats(&arena);if(arena.os_resident>peak_arena_resident)peak_arena_resident=arena.os_resident;
}
static void completed_array(int n,int is_inline){make_array_success++;make_array_n8+=n==8;inline_births+=is_inline;if((make_array_success&255)==0)sample_state();}
static void dump(void){struct rusage u;getrusage(RUSAGE_SELF,&u);fprintf(stderr,"INLINE8_RESULT make_success=%llu make_n8=%llu inline_births=%llu gc_array_births=%llu gc_array_requested_bytes=%llu backing_malloc=%llu backing_malloc_bytes=%llu backing_realloc=%llu backing_realloc_bytes=%llu backing_free=%llu spills=%llu major=%llu minor=%llu fiber_minor=%llu process_minor=%llu pressure_last_sample=%llu peak_sample_pages=%zu peak_sample_live_slots=%zu peak_sample_slot_bytes=%zu peak_sample_arena_resident=%zu peak_rss_platform=%ld sizeof_array=%zu sizeof_value=%zu\n",(unsigned long long)make_array_success,(unsigned long long)make_array_n8,(unsigned long long)inline_births,(unsigned long long)array_births,(unsigned long long)array_gc_bytes,(unsigned long long)malloc_calls,(unsigned long long)malloc_bytes,(unsigned long long)realloc_calls,(unsigned long long)realloc_bytes,(unsigned long long)free_calls,(unsigned long long)spills,(unsigned long long)last_major,(unsigned long long)last_minor,(unsigned long long)last_fiber,(unsigned long long)last_process,(unsigned long long)last_pressure,peak_pages,peak_live_slots,peak_slot_bytes,peak_arena_resident,u.ru_maxrss,sizeof(BenderArray),sizeof(Bender));}
#define main inline8_original_main
#include "../src/mainclient/shell.c"
#undef main
int main(int argc,char **argv){bender_native_work_counters(1); /* AI-authored: the work counters are opt-in since P3h */
atexit(dump);int status=inline8_original_main(argc,argv);fprintf(stderr,"INLINE8_SHELL_RETURN status=%d\n",status);return status;}

/* Untimed standalone-probe allocator attribution, never compiled by make. */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <stdint.h>
typedef struct G1cSite { const char *file; int line; size_t live, bytes, births; } G1cSite;
typedef struct G1cAllocation { struct G1cAllocation *next; void *p; size_t bytes; int site; } G1cAllocation;
static G1cSite g1c_sites[1024];
static int g1c_nsites;
static G1cAllocation *g1c_allocations[65536];
static pthread_mutex_t g1c_lock = PTHREAD_MUTEX_INITIALIZER;
static void g1c_record(void *p, size_t bytes, const char *file, int line) {
    if (!p) return;
    pthread_mutex_lock(&g1c_lock);
    int i=0;
    while (i<g1c_nsites && (g1c_sites[i].file!=file || g1c_sites[i].line!=line)) i++;
    if (i==g1c_nsites) { if (i==1024) abort(); g1c_sites[i].file=file;g1c_sites[i].line=line;g1c_nsites++; }
    G1cAllocation *a=malloc(sizeof(*a));if(!a)abort();
    unsigned h=((uintptr_t)p>>4)%65536;
    a->p=p;a->bytes=bytes;a->site=i;a->next=g1c_allocations[h];g1c_allocations[h]=a;
    g1c_sites[i].live++;g1c_sites[i].bytes+=bytes;g1c_sites[i].births++;
    pthread_mutex_unlock(&g1c_lock);
}
static void g1c_forget(void *p) {
    if (!p) return;
    pthread_mutex_lock(&g1c_lock);
    unsigned h=((uintptr_t)p>>4)%65536;
    G1cAllocation **link=&g1c_allocations[h];
    while(*link && (*link)->p!=p)link=&(*link)->next;
    if(*link){G1cAllocation *a=*link;*link=a->next;g1c_sites[a->site].live--;g1c_sites[a->site].bytes-=a->bytes;free(a);}
    pthread_mutex_unlock(&g1c_lock);
}
static void *g1c_malloc(size_t n,const char *f,int l){void *p=malloc(n);g1c_record(p,n,f,l);return p;}
static void *g1c_calloc(size_t n,size_t s,const char *f,int l){void *p=calloc(n,s);g1c_record(p,n*s,f,l);return p;}
static void *g1c_realloc(void *p,size_t n,const char *f,int l){g1c_forget(p);void *q=realloc(p,n);g1c_record(q,n,f,l);return q;}
static void g1c_free(void *p){g1c_forget(p);free(p);}
static void g1c_dump(void){pthread_mutex_lock(&g1c_lock);for(int i=0;i<g1c_nsites;i++)if(g1c_sites[i].bytes>4096)fprintf(stderr,"ALLOCSITE file=%s line=%d live=%zu bytes=%zu births=%zu\n",g1c_sites[i].file,g1c_sites[i].line,g1c_sites[i].live,g1c_sites[i].bytes,g1c_sites[i].births);pthread_mutex_unlock(&g1c_lock);}
#define bender_malloc(X) g1c_malloc((X),__FILE__,__LINE__)
#define bender_calloc(X,Y) g1c_calloc((X),(Y),__FILE__,__LINE__)
#define bender_realloc(X,Y) g1c_realloc((X),(Y),__FILE__,__LINE__)
#define bender_free(X) g1c_free((X))

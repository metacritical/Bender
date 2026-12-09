/* AI-authored pure fake-callback policy candidate. No interposition or VM. */
#include "bender-allocator-identity-policy.h"
#include <errno.h>
#include <string.h>

static void latch(BAIPolicy *p, BAIFault reason) {
    if (p->fault==BAI_VALID) p->fault=reason;
}

static bool separate(const BAIPolicy *p, const void *out, size_t n) {
    uintptr_t a=(uintptr_t)p,b=(uintptr_t)out;
    return out && a<=UINTPTR_MAX-sizeof(*p) && b<=UINTPTR_MAX-n &&
           (b+n<=a || a+sizeof(*p)<=b);
}

bool bai_policy_arm(BAIPolicy *p, bool owner, const BAISite *sites, size_t count, bool zero) {
    if (!owner || p->used || count==0 || count>BAI_SITE_CAP || !separate(p,sites,count*sizeof *sites)) return false;
    for (size_t i=0;i<count;++i)
        if (sites[i].phase>=CLT_PHASES || (unsigned)sites[i].symbol>=BAI_SYMBOL_COUNT) return false;
    memcpy(p->sites,sites,count*sizeof *sites);
    p->site_count=count; p->darwin_realloc_zero=zero; p->used=p->active=true;
    return true;
}

BAIFault bai_policy_phase(BAIPolicy *p, bool owner) {
    if (!owner || !p->active || p->forwarding) return BAI_CONTROL;
    if (p->fault==BAI_VALID && !clt_next_phase(&p->table)) latch(p,BAI_TABLE);
    return p->fault;
}

BAILookup bai_policy_lookup(const BAIPolicy *p, bool owner, uintptr_t key, size_t *out) {
    if (!owner || !p->active || p->forwarding || p->fault!=BAI_VALID || !separate(p,out,sizeof *out)) return BAI_FAULT;
    return clt_lookup(&p->table,key,out)?BAI_HIT:BAI_MISS;
}

BAIFault bai_policy_sample(BAIPolicy *p, bool owner, BAISample *out, bool stop) {
    if (!owner || !p->active || p->forwarding || !separate(p,out,sizeof *out)) return BAI_CONTROL;
    if (stop) p->active=false;
    if (p->fault!=BAI_VALID) return p->fault;
    const CLT *t=&p->table;
    *out=(BAISample){t->current,t->peak,t->phase_peak[t->phase],t->live,t->allocations,t->retires,t->resizes,t->phase};
    return BAI_VALID;
}

typedef struct { bool outer, count; } Forward;
static Forward begin(BAIPolicy *p, BAICall call, BAISymbol symbol, uintptr_t old, size_t n, size_t unit) {
    if (!p->active) return (Forward){0};
    if (!call.owner) { latch(p,BAI_FOREIGN); return (Forward){0}; }
    if (p->forwarding) { latch(p,BAI_NESTED); return (Forward){0}; }
    p->forwarding=true;
    if (p->fault!=BAI_VALID) return (Forward){true,false};
    if (!call.target) {
        if (old && clt_lookup(&p->table,old,NULL)) latch(p,BAI_EXCLUDED_KEY);
        return (Forward){true,false};
    }
    if (call.site>=p->site_count || p->sites[call.site].symbol!=symbol || p->sites[call.site].phase!=p->table.phase) {
        latch(p,BAI_SITE); return (Forward){true,false};
    }
    if (p->calls[call.site]==SIZE_MAX) { latch(p,BAI_CALL_CAP); return (Forward){true,false}; }
    if (symbol==BAI_CALLOC && n && unit>SIZE_MAX/n) latch(p,BAI_OVERFLOW);
    else if ((symbol==BAI_REALLOC || symbol==BAI_FREE) && old && !clt_lookup(&p->table,old,NULL)) latch(p,BAI_MISSING);
    else if (symbol==BAI_REALLOC && old && !n && !p->darwin_realloc_zero) latch(p,BAI_REALLOC_UNQUALIFIED);
    return (Forward){true,p->fault==BAI_VALID};
}

static bool end(BAIPolicy *p, Forward token) {
    if (token.outer) p->forwarding=false;
    return token.count && p->fault==BAI_VALID;
}

static void record(BAIPolicy *p, BAICall call, BAISymbol op, uintptr_t old, uintptr_t result, size_t n, size_t unit, int status) {
    bool ok;
    if ((status || !result) && op!=BAI_FREE) { latch(p,BAI_ALLOC_FAILURE); return; }
    switch (op) {
    case BAI_CALLOC: ok=clt_calloc(&p->table,result,n,unit); break;
    case BAI_REALLOC: ok=clt_realloc(&p->table,old,result,n); break;
    case BAI_FREE: ok=clt_free(&p->table,old); break;
    default: ok=clt_alloc(&p->table,result,n); break;
    }
    if (ok) ++p->calls[call.site]; else latch(p,BAI_TABLE);
}

#define FORWARD(OP, OLD, N, U) int before=errno; Forward token=begin(p,c,(OP),(OLD),(N),(U)); errno=before
#define RECORD(OP, OLD, RESULT, N, UNIT, STATUS) do { if (end(p,token)) record(p,c,(OP),(OLD),(RESULT),(N),(UNIT),(STATUS)); errno=after; } while (0)

void *bai_policy_malloc(BAIPolicy *p, BAICall c, void *(*f)(size_t), size_t n) {
    FORWARD(BAI_MALLOC,0,n,0); void *r=f(n); int after=errno;
    RECORD(BAI_MALLOC,0,(uintptr_t)r,n,0,0); return r;
}
void *bai_policy_calloc(BAIPolicy *p, BAICall c, void *(*f)(size_t,size_t), size_t n, size_t unit) {
    FORWARD(BAI_CALLOC,0,n,unit); void *r=f(n,unit); int after=errno;
    RECORD(BAI_CALLOC,0,(uintptr_t)r,n,unit,0); return r;
}
void bai_policy_free(BAIPolicy *p, BAICall c, void (*f)(void *), void *ptr) {
    uintptr_t old=(uintptr_t)ptr;
    FORWARD(BAI_FREE,old,0,0); f(ptr); int after=errno;
    RECORD(BAI_FREE,old,0,0,0,0);
}
void *bai_policy_realloc(BAIPolicy *p, BAICall c, void *(*f)(void *,size_t), void *ptr,size_t n) {
    uintptr_t old=(uintptr_t)ptr;
    FORWARD(BAI_REALLOC,old,n,0); void *r=f(ptr,n); int after=errno;
    RECORD(BAI_REALLOC,old,(uintptr_t)r,n,0,0); return r;
}
int bai_policy_posix_memalign(BAIPolicy *p, BAICall c, int (*f)(void **,size_t,size_t),void **out,size_t align,size_t n) {
    FORWARD(BAI_POSIX_MEMALIGN,0,n,0); int r=f(out,align,n); int after=errno;
    if (end(p,token)) record(p,c,BAI_POSIX_MEMALIGN,0,r?0:(uintptr_t)*out,n,0,r);
    errno=after; return r;
}
void *bai_policy_aligned_alloc(BAIPolicy *p, BAICall c, void *(*f)(size_t,size_t),size_t align,size_t n) {
    FORWARD(BAI_ALIGNED_ALLOC,0,n,0); void *r=f(align,n); int after=errno;
    RECORD(BAI_ALIGNED_ALLOC,0,(uintptr_t)r,n,0,0); return r;
}

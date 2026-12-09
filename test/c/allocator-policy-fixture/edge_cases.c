/* AI-authored isolated synthetic policy tests. Callbacks return static storage. */
#include "bender-allocator-identity-policy.h"
#include "require.h"
#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

static BAIPolicy p;
static CLT saved;
static _Alignas(64) unsigned char a[64],b[64],c[64];
static BAISite sites[]={{0,BAI_MALLOC},{0,BAI_CALLOC},{0,BAI_FREE},{0,BAI_REALLOC},
    {0,BAI_POSIX_MEMALIGN},{0,BAI_ALIGNED_ALLOC},{1,BAI_MALLOC}};
#define TARGET(i) ((BAICall){true,true,(i)})
#define OTHER ((BAICall){true,false,99})
#define FOREIGN ((BAICall){false,true,0})
static size_t calls, n1,n2;
static void *output,*old;
static int status, nesting;
static void **slot;
static size_t counts[BAI_SITE_CAP];

static void see(void) { REQUIRE(errno==EINTR); ++calls; errno=ERANGE; }
static void *one(size_t n) {
    REQUIRE(n==n1); see();
    if (nesting) {
        nesting=0; errno=EINTR;
        REQUIRE(bai_policy_malloc(&p,TARGET(0),one,n)==output);
        REQUIRE(errno==ERANGE);
    }
    return output;
}
static void *two(size_t n,size_t u) {
    REQUIRE(n==n1 && u==n2); see();
    if (nesting) { errno=EINTR; REQUIRE(one(n)==output); errno=ERANGE; }
    return output;
}
static void release(void *v) { REQUIRE(v==old); see(); }
static void *resize(void *v,size_t n) { REQUIRE(v==old && n==n1); see(); old=NULL; return output; }
static int posix(void **out,size_t n,size_t u) { REQUIRE(out==slot && n==n1 && u==n2); see(); if (!status) *out=output; return status; }
static void setup(int zero) {
    memset(&p,0,sizeof p); calls=0; n1=n2=0; output=old=NULL; slot=NULL; status=nesting=0;
    REQUIRE(!bai_policy_arm(&p,false,sites,7,zero));
    REQUIRE(!bai_policy_arm(&p,true,sites,BAI_SITE_CAP+1,zero));
    BAISite bad[]={{CLT_PHASES, BAI_FREE},{0,BAI_SYMBOL_COUNT}};
    REQUIRE(!bai_policy_arm(&p,true,bad,1,zero) && !bai_policy_arm(&p,true,bad+1,1,zero));
    REQUIRE(bai_policy_arm(&p,true,sites,7,zero));
    REQUIRE(!bai_policy_arm(&p,true,sites,7,zero));
}
static void expect(size_t before) { REQUIRE(calls==before+1 && errno==ERANGE); }
static void malloc_case(BAICall call,size_t n,void *r) {
    size_t before=calls; n1=n; output=r; errno=EINTR;
    REQUIRE(bai_policy_malloc(&p,call,one,n)==r); expect(before);
}
static void calloc_case(size_t n,size_t u,void *r) {
    size_t before=calls; n1=n; n2=u; output=r; errno=EINTR;
    REQUIRE(bai_policy_calloc(&p,TARGET(1),two,n,u)==r); expect(before);
}
static void free_case(BAICall call,void *v) {
    size_t before=calls; old=v; errno=EINTR;
    bai_policy_free(&p,call,release,v); expect(before);
}
static void realloc_case(BAICall call,void *v,size_t n,void *r) {
    size_t before=calls; old=v; n1=n; output=r; errno=EINTR;
    REQUIRE(bai_policy_realloc(&p,call,resize,v,n)==r); expect(before);
}
static void posix_case(void **out,int ret,size_t n,void *r) {
    size_t before=calls; slot=out; status=ret; n1=64; n2=n; output=r; errno=EINTR;
    REQUIRE(bai_policy_posix_memalign(&p,TARGET(4),posix,out,64,n)==ret); expect(before);
}
static void query(void *v,BAILookup kind,size_t bytes) {
    size_t scratch=987654;
    REQUIRE(bai_policy_lookup(&p,true,(uintptr_t)v,&scratch)==kind);
    REQUIRE(scratch==(kind==BAI_HIT?bytes:987654));
}
static BAISample sample(void) {
    BAISample s;
    REQUIRE(bai_policy_sample(&p,true,&s,false)==BAI_VALID); return s;
}
static void snapshot(void) {
    memcpy(&saved,&p.table,sizeof saved);
    memcpy(counts,p.calls,sizeof counts);
}
static void frozen(BAIFault reason,CLTFault table_fault) {
    REQUIRE(p.fault==reason && p.table.fault==table_fault);
    saved.fault=table_fault;
    REQUIRE(!memcmp(&saved,&p.table,sizeof saved) && !memcmp(counts,p.calls,sizeof counts));
    BAISample v, before;
    memset(&v,0xa5,sizeof v); memcpy(&before,&v,sizeof v);
    query(a,BAI_FAULT,0);
    REQUIRE(bai_policy_sample(&p,false,&v,true)==BAI_CONTROL && p.active);
    REQUIRE(bai_policy_sample(&p,true,&v,false)==reason && !memcmp(&v,&before,sizeof v));
}

static void good(void) {
    setup(1); malloc_case(TARGET(0),10,a); calloc_case(0,SIZE_MAX,b); query(b,BAI_HIT,0);
    realloc_case(TARGET(3),a,33,a); query(a,BAI_HIT,33);
    realloc_case(TARGET(3),a,20,c); query(a,BAI_MISS,0); query(c,BAI_HIT,20);
    realloc_case(TARGET(3),c,0,c); query(c,BAI_HIT,0);
    free_case(TARGET(2),NULL); free_case(TARGET(2),b); free_case(TARGET(2),c);
    realloc_case(TARGET(3),NULL,5,a);
    void *box=c;
    posix_case(&box,0,37,b); REQUIRE(box==b); query(b,BAI_HIT,37);
    n1=64; n2=64; output=c; size_t before=calls; errno=EINTR;
    REQUIRE(bai_policy_aligned_alloc(&p,TARGET(5),two,64,64)==c); expect(before);
    BAISample s=sample(); REQUIRE(s.current==106 && s.peak==106 && s.phase_peak==106 && s.live==3 && s.allocations==5 && s.retires==2 && s.resizes==3);
    size_t external=calls; malloc_case(OTHER,999,c); REQUIRE(calls==external+1 && sample().allocations==5);
    REQUIRE(bai_policy_phase(&p,true)==BAI_VALID); free_case(OTHER,NULL);
    REQUIRE(!p.calls[6] && sample().phase_peak==106 && sample().phase==1);
    REQUIRE(bai_policy_sample(&p,true,&s,true)==BAI_VALID); REQUIRE(!p.active);
    malloc_case(TARGET(6),12,b); query(b,BAI_FAULT,0);
    puts("valid transitions, all six exact forwards, site phase and stop");
}

static void refuses(void) {
    setup(0); malloc_case(TARGET(0),10,a); snapshot(); realloc_case(TARGET(3),a,0,b); frozen(BAI_REALLOC_UNQUALIFIED,CLT_VALID);
    setup(1); malloc_case(TARGET(0),10,a); snapshot(); realloc_case(TARGET(3),a,0,NULL); frozen(BAI_ALLOC_FAILURE,CLT_VALID);
    free_case(TARGET(2),a); frozen(BAI_ALLOC_FAILURE,CLT_VALID);
    setup(1); malloc_case(TARGET(0),10,a); snapshot(); realloc_case(TARGET(3),a,9,NULL); frozen(BAI_ALLOC_FAILURE,CLT_VALID);
    setup(1); snapshot(); realloc_case(TARGET(3),a,4,b); frozen(BAI_MISSING,CLT_VALID);
    setup(1); snapshot(); free_case(TARGET(2),a); frozen(BAI_MISSING,CLT_VALID);
    setup(1); snapshot(); calloc_case(SIZE_MAX,2,NULL); frozen(BAI_OVERFLOW,CLT_VALID);
    setup(1); snapshot(); calloc_case(SIZE_MAX,2,a); frozen(BAI_OVERFLOW,CLT_VALID);
    setup(1); snapshot(); n1=SIZE_MAX; n2=2; output=a; nesting=1; errno=EINTR;
    REQUIRE(bai_policy_calloc(&p,TARGET(1),two,n1,n2)==a && calls==3 && errno==ERANGE);
    frozen(BAI_OVERFLOW,CLT_VALID);
    setup(1); snapshot(); posix_case(NULL,EINVAL,4,a); frozen(BAI_ALLOC_FAILURE,CLT_VALID);
    setup(1); snapshot(); void *box=b; posix_case(&box,ENOMEM,4,a); REQUIRE(box==b); frozen(BAI_ALLOC_FAILURE,CLT_VALID);
    setup(1); malloc_case(TARGET(0),2,a); snapshot(); malloc_case(TARGET(0),4,a); frozen(BAI_TABLE,CLT_DUPLICATE);
    puts("realloc and calloc outcomes, POSIX output, duplicate and sticky faults");
}

static void scope(void) {
    setup(1); snapshot(); malloc_case(TARGET(7),11,a); frozen(BAI_SITE,CLT_VALID);
    setup(1); snapshot(); free_case(TARGET(0),NULL); frozen(BAI_SITE,CLT_VALID);
    setup(1); snapshot(); malloc_case(TARGET(6),11,a); frozen(BAI_SITE,CLT_VALID);
    setup(1); REQUIRE(bai_policy_phase(&p,true)==BAI_VALID); malloc_case(TARGET(6),7,a); REQUIRE(sample().current==7 && p.calls[6]==1);
    setup(1); malloc_case(TARGET(0),0,a); snapshot(); free_case(OTHER,a); frozen(BAI_EXCLUDED_KEY,CLT_VALID);
    setup(1); malloc_case(TARGET(0),1,a); snapshot(); realloc_case(OTHER,a,16,NULL); frozen(BAI_EXCLUDED_KEY,CLT_VALID);
    setup(1); malloc_case(TARGET(0),1,a); snapshot(); free_case(OTHER,b); REQUIRE(!p.fault && !memcmp(&saved,&p.table,sizeof saved));
    setup(1); snapshot(); malloc_case(FOREIGN,5,a); frozen(BAI_FOREIGN,CLT_VALID);
    for (unsigned i=0;i<2;++i) {
        setup(1); snapshot(); output=a; n1=5; nesting=1; errno=EINTR;
        REQUIRE(bai_policy_malloc(&p,i?OTHER:TARGET(0),one,5)==a);
        REQUIRE(calls==2 && errno==ERANGE && !p.forwarding); frozen(BAI_NESTED,CLT_VALID);
    }
    BAISample s={0}; REQUIRE(bai_policy_sample(&p,true,&s,true)==BAI_NESTED && !p.active);
    malloc_case(FOREIGN,12,b); REQUIRE(p.fault==BAI_NESTED);
    puts("bounded phase/site validation, excluded and nested/foreign paths");
}

static void controls(void) {
    setup(1); malloc_case(TARGET(0),0,a); snapshot(); query(a,BAI_HIT,0);
    REQUIRE(bai_policy_lookup(&p,true,(uintptr_t)a,&p.table.current)==BAI_FAULT);
    REQUIRE(bai_policy_lookup(&p,true,(uintptr_t)a,(size_t *)(UINTPTR_MAX-1))==BAI_FAULT);
    REQUIRE(bai_policy_sample(&p,true,(BAISample *)&p.table,true)==BAI_CONTROL);
    REQUIRE(p.active && !memcmp(&saved,&p.table,sizeof saved));
    for (unsigned i=1;i<CLT_PHASES;++i) REQUIRE(bai_policy_phase(&p,true)==BAI_VALID);
    snapshot(); REQUIRE(bai_policy_phase(&p,true)==BAI_TABLE); frozen(BAI_TABLE,CLT_PHASE_CAP);
    memset(&p,0,sizeof p); calls=0;
    BAISite max[BAI_SITE_CAP]; for (unsigned i=0;i<BAI_SITE_CAP;++i) max[i]=(BAISite){0,BAI_FREE};
    REQUIRE(bai_policy_arm(&p,true,max,BAI_SITE_CAP,true));
    free_case(TARGET(BAI_SITE_CAP-1),NULL); REQUIRE(p.calls[BAI_SITE_CAP-1]==1 && sample().retires==0);
    snapshot(); free_case(TARGET(BAI_SITE_CAP),NULL); frozen(BAI_SITE,CLT_VALID);
    puts("nonpublication, overlap and interval overflow, phase and site limits");
}

static void call_quota(void) {
    memset(&p,0,sizeof p);
    calls=0;
    BAISite max[BAI_SITE_CAP];
    for (unsigned i=0;i<BAI_SITE_CAP;++i) max[i]=(BAISite){0,BAI_MALLOC};
    REQUIRE(bai_policy_arm(&p,true,max,BAI_SITE_CAP,true));
    const unsigned last=BAI_SITE_CAP-1;
    /* Seed only the synthetic per-site counter, not the outcome table. */
    p.calls[last]=SIZE_MAX-1;
    malloc_case(TARGET(last),7,a);
    REQUIRE(p.calls[last]==SIZE_MAX && p.calls[0]==0 && !p.forwarding);
    query(a,BAI_HIT,7);
    BAISample s=sample();
    REQUIRE(s.current==7 && s.live==1 && s.allocations==1);
    snapshot();
    malloc_case(TARGET(last),11,b);
    REQUIRE(!p.forwarding);
    frozen(BAI_CALL_CAP,CLT_VALID);
    malloc_case(TARGET(0),13,c);
    REQUIRE(!p.forwarding && calls==3);
    frozen(BAI_CALL_CAP,CLT_VALID);
    REQUIRE(bai_policy_sample(&p,true,&s,true)==BAI_CALL_CAP && !p.active);
    puts("site quota: last event commits; later forwards keep accounting frozen");
}

int main(void) { good(); refuses(); scope(); controls(); call_quota(); return 0; }

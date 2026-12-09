/* AI-authored direct-index reference sequence for the isolated fake policy. */
#include "bender-allocator-identity-policy.h"
#include "require.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>

#define KEYS 97u
#define EVENT_COUNT 100000u
static BAIPolicy p;
static CLT checkpoint;
static size_t checkpoint_calls[BAI_SITE_CAP];
static _Alignas(64) unsigned char storage[KEYS][64];
static struct Row { bool live; size_t n; } keys[KEYS];
static BAISample m;
static size_t calls[BAI_SITE_CAP], exactly_one, expected_n, expected_other;
static void *expected_old,*returned;
static void **expected_out;
static unsigned int failures;
static uint64_t state=UINT64_C(0x9e3779b97f4a7c15), checksum;
static size_t moved_count, inplace_count, null_free_count, zero_count, external_count;

static uint32_t next(void) {
    state^=state>>12; state^=state<<25; state^=state>>27;
    return (uint32_t)((state*UINT64_C(2685821657736338717))>>32);
}
static void callback(void) { REQUIRE(errno==EINTR); ++exactly_one; errno=ENOTTY; }
static void *one(size_t n) { REQUIRE(n==expected_n); callback(); return returned; }
static void *two(size_t n,size_t q) { REQUIRE(n==expected_n && q==expected_other); callback(); return returned; }
static void release(void *v) { REQUIRE(v==expected_old); callback(); }
static void *resize(void *v,size_t n) { REQUIRE(v==expected_old && n==expected_n); callback(); return returned; }
static int align_posix(void **o,size_t a,size_t n) {
    REQUIRE(o==expected_out && a==expected_n && n==expected_other); callback();
    if (!failures) *o=returned;
    return failures?ENOMEM:0;
}
static unsigned select_key(bool have) {
    unsigned h=next()%KEYS;
    for(unsigned i=0;i<KEYS;++i) { unsigned j=(h+i)%KEYS; if(keys[j].live==have)return j; }
    return KEYS;
}
static void check(void) {
    BAISample actual;
    REQUIRE(bai_policy_sample(&p,true,&actual,false)==BAI_VALID);
    size_t cur=0, live=0;
    for(unsigned i=0;i<KEYS;++i) if(keys[i].live){ cur+=keys[i].n; ++live; }
    REQUIRE(cur==m.current && live==m.live);
    REQUIRE(actual.phase==m.phase && actual.current==m.current && actual.peak==m.peak && actual.phase_peak==m.phase_peak);
    REQUIRE(actual.live==m.live && actual.allocations==m.allocations && actual.resizes==m.resizes && actual.retires==m.retires);
    REQUIRE(!memcmp(calls,p.calls,sizeof calls));
    for(unsigned i=0;i<KEYS;++i){
        size_t n=SIZE_MAX; BAILookup hit=bai_policy_lookup(&p,true,(uintptr_t)storage[i],&n);
        REQUIRE(hit==(keys[i].live?BAI_HIT:BAI_MISS) && n==(keys[i].live?keys[i].n:SIZE_MAX));
    }
    checksum=checksum*UINT64_C(0x100000001b3) + actual.current + actual.resizes + actual.peak;
}
static void event(void) {
    unsigned op=next()%7, src=select_key(true), dst=select_key(false); size_t n=next()%129;
    if (dst==KEYS && op!=BAI_FREE) op=BAI_FREE;
    if ((op==BAI_REALLOC || op==BAI_FREE) && src!=KEYS && (next()&3)==0) src=KEYS;
    if (op==6 && dst==KEYS) op=BAI_FREE;
    bool foreign_image=op==6;
    if (foreign_image) { op=BAI_MALLOC; ++external_count; }
    if (op==BAI_REALLOC && src!=KEYS && next()&1) dst=src;
    if (op==BAI_ALIGNED_ALLOC) n=n/64*64;
    size_t site=6*m.phase+op;
    BAICall c={true,!foreign_image,(unsigned)site};
    expected_old=src==KEYS?NULL:storage[src]; returned=dst==KEYS?NULL:storage[dst];
    size_t before=exactly_one; errno=EINTR; void *value=NULL;
    switch(op) {
    case BAI_MALLOC: expected_n=n; REQUIRE(bai_policy_malloc(&p,c,one,n)==returned); break;
    case BAI_CALLOC: expected_n=n; expected_other=3; REQUIRE(bai_policy_calloc(&p,c,two,n,3)==returned); n*=3; break;
    case BAI_FREE: bai_policy_free(&p,c,release,expected_old); break;
    case BAI_REALLOC: expected_n=n; REQUIRE(bai_policy_realloc(&p,c,resize,expected_old,n)==returned); break;
    case BAI_POSIX_MEMALIGN: expected_n=64; expected_other=n; expected_out=&value; REQUIRE(!bai_policy_posix_memalign(&p,c,align_posix,&value,64,n) && value==returned); break;
    case BAI_ALIGNED_ALLOC: expected_n=64; expected_other=n; REQUIRE(bai_policy_aligned_alloc(&p,c,two,64,n)==returned); break;
    default: REQUIRE(false);
    }
    REQUIRE(exactly_one==before+1 && errno==ENOTTY);
    if (!foreign_image) {
        ++calls[site];
        if (op==BAI_FREE){
            if(src!=KEYS){ ++m.retires; --m.live; m.current-=keys[src].n; keys[src].live=false; }
            else ++null_free_count;
        } else if (op==BAI_REALLOC && src!=KEYS){
            REQUIRE(keys[src].live && (dst==src || !keys[dst].live));
            if(dst==src) ++inplace_count; else ++moved_count;
            ++m.resizes; m.current-=keys[src].n; keys[src].live=false;
            keys[dst]=(struct Row){true,n}; m.current+=n;
        } else {
            REQUIRE(dst!=KEYS && !keys[dst].live); ++m.live; ++m.allocations; keys[dst]=(struct Row){true,n}; m.current+=n;
        }
        if(op!=BAI_FREE && n==0) ++zero_count;
        if (m.current>m.peak) m.peak=m.current;
        if (m.current>m.phase_peak) m.phase_peak=m.current;
    }
    check();
}
static void faulted(void) {
    unsigned idx=select_key(true); REQUIRE(idx!=KEYS);
    memcpy(&checkpoint,&p.table,sizeof checkpoint); memcpy(checkpoint_calls,p.calls,sizeof checkpoint_calls);
    size_t n=exactly_one; errno=EINTR; expected_old=storage[idx]; returned=NULL; expected_n=16;
    REQUIRE(bai_policy_realloc(&p,(BAICall){true,false,BAI_SITE_CAP},resize,storage[idx],16)==NULL);
    REQUIRE(p.fault==BAI_EXCLUDED_KEY && n+1==exactly_one && errno==ENOTTY);
    for(unsigned i=0;i<1000;++i){
        errno=EINTR; expected_n=next(); returned=storage[i%KEYS];
        REQUIRE(bai_policy_malloc(&p,(BAICall){i%2==0,i%3==0,UINT32_MAX},one,expected_n)==returned);
        REQUIRE(errno==ENOTTY && p.fault==BAI_EXCLUDED_KEY);
    }
    REQUIRE(exactly_one==n+1001);
    REQUIRE(!memcmp(&checkpoint,&p.table,sizeof checkpoint) && !memcmp(checkpoint_calls,p.calls,sizeof checkpoint_calls));
    BAISample s, mem; memset(&s,0xa5,sizeof s); memcpy(&mem,&s,sizeof s);
    REQUIRE(bai_policy_sample(&p,true,&s,true)==BAI_EXCLUDED_KEY && !p.active && !memcmp(&s,&mem,sizeof s));
}
static unsigned nested_calls;
static void *nested(size_t n) {
    REQUIRE(n==17 && errno==EAGAIN); ++nested_calls; errno=ENOSPC; return storage[1];
}
static void *outer(size_t n) {
    REQUIRE(n==13 && errno==EINTR); ++nested_calls;
    BAISample s, keep; memset(&s,0x5a,sizeof s); memcpy(&keep,&s,sizeof s);
    size_t out=91;
    REQUIRE(bai_policy_phase(&p,true)==BAI_CONTROL);
    REQUIRE(bai_policy_lookup(&p,true,(uintptr_t)storage[0],&out)==BAI_FAULT && out==91);
    REQUIRE(bai_policy_sample(&p,true,&s,true)==BAI_CONTROL && p.active && !memcmp(&keep,&s,sizeof s));
    REQUIRE(p.fault==BAI_VALID);
    errno=EAGAIN;
    REQUIRE(bai_policy_malloc(&p,(BAICall){true,true,0},nested,17)==storage[1]);
    REQUIRE(errno==ENOSPC && p.fault==BAI_NESTED && p.forwarding);
    errno=ERANGE; return storage[0];
}
static void errno_control(void) {
    memset(&p,0,sizeof p); BAISite row={0,BAI_MALLOC};
    REQUIRE(bai_policy_arm(&p,true,&row,1,true));
    errno=EINTR;
    REQUIRE(bai_policy_malloc(&p,(BAICall){true,true,0},outer,13)==storage[0]);
    REQUIRE(errno==ERANGE && nested_calls==2 && p.fault==BAI_NESTED && !p.forwarding && p.active);
    REQUIRE(!p.calls[0] && !p.table.live && !p.table.current);
    puts("reentrant control refusal and distinct outer/inner errno verified");
}
int main(void) {
    BAISite sites[60];
    for(unsigned i=0;i<60;++i)sites[i]=(BAISite){i/6,(BAISymbol)(i%6)};
    REQUIRE(bai_policy_arm(&p,true,sites,60,true));
    check();
    for(unsigned i=0;i<EVENT_COUNT;++i){
        if(i && i%10000==0){ REQUIRE(bai_policy_phase(&p,true)==BAI_VALID); ++m.phase; m.phase_peak=m.current; check(); }
        event();
    }
    for(unsigned i=0;i<60;++i) REQUIRE(calls[i]>0);
    REQUIRE(moved_count && inplace_count && null_free_count && zero_count && external_count);
    faulted();
    printf("%u events + 1001 frozen forwards, 10 phases, checksum=%016llx\n",EVENT_COUNT,(unsigned long long)checksum);
    printf("alloc %zu retire %zu resize %zu (moved %zu in-place %zu) null-free %zu zero %zu excluded %zu final %zu peak %zu\n",m.allocations,m.retires,m.resizes,moved_count,inplace_count,null_free_count,zero_count,external_count,m.current,m.peak);
    errno_control();
}

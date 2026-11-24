#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static Bender eval(BenderTable *env,const char *src){ Bender out; assert(!bender_dostring(env,src,"wire",&out)); return out; }
int main(int argc,char **argv){assert(argc==4); bender_init();bender_vm.quantum=0;BenderTable*env=bender_core_env(NULL);bender_gcroot(bender_wrap_table(env)); const char *kind=argv[2];
 if(!strcmp(argv[1],"write")) {Bender x;
 if(!strcmp(kind,"fresh")) x=eval(env,"(fiber/new (fn [] 42))");
 else if(!strcmp(kind,"suspended")) x=eval(env,"(let [f (fiber/new (fn [] (yield 1) 42))] (resume f) f)");
 else if(!strcmp(kind,"multiframe")) x=eval(env,"(let [f (fiber/new (fn [] (def g (fn [] (yield 1) 42)) (def r (g)) r))] (resume f) f)");
 else if(!strcmp(kind,"child")) x=eval(env,"(let [inner (fiber/new (fn [] (yield 1) 42) :e) outer (fiber/new (fn [] (resume inner)))] (resume outer) outer)");
 else { Bender fn=eval(env,"(fn [] (def f (fn [x y] x)) (def r (f 123 456)) r)"); bender_gcroot(fn); BenderFiber*f=bender_fiber(bender_unwrap_function(fn),64,0,NULL); bender_gcroot(bender_wrap_fiber(f)); bender_vm.quantum=1;bender_vm.quantum_inherit=1;Bender out; assert(bender_continue(f,bender_wrap_nil(),&out)==BENDER_SIGNAL_INTERRUPT); bender_vm.quantum=0; assert(f->stacktop-f->stackstart==2); Bender e=eval(env,"@{:wire 77}"); Bender c=eval(env,"(fiber/new (fn [] 42))"); f->env=bender_unwrap_table(e); f->child=bender_unwrap_fiber(c); x=bender_wrap_fiber(f); }
 bender_gcroot(x); BenderFiber*f=bender_unwrap_fiber(x); BenderBuffer*b=bender_buffer(0); bender_gcroot(bender_wrap_buffer(b));bender_marshal(b,x,NULL,0);FILE*o=fopen(argv[3],"wb");assert(o);assert(fwrite(b->data,1,b->count,o)==(size_t)b->count);fclose(o); printf("write %s tag=%u pending=%d child=%d env=%d frameprev=%d size=%d\n",kind,b->data[0],f->stacktop-f->stackstart,!!f->child,!!f->env,bender_fiber_frame(f)->prevframe,b->count);
 } else {FILE*i=fopen(argv[3],"rb");assert(i); fseek(i,0,SEEK_END);long n=ftell(i);rewind(i);uint8_t*b=malloc(n);assert(b&&fread(b,1,n,i)==(size_t)n);fclose(i);BenderTryState st; BenderSignal s=bender_try(&st); if(!s){const uint8_t*next; Bender x=bender_unmarshal(b,n,0,NULL,&next);assert(next==b+n);BenderFiber*f=bender_unwrap_fiber(x);printf("read %s tag=%u pending=%d child=%d env=%d prev=%d",kind,b[0],f->stacktop-f->stackstart,!!f->child,!!f->env,bender_fiber_frame(f)->prevframe);if(!strcmp(kind,"child")) {assert(f->child); assert(bender_fiber_status(f->child)==BENDER_STATUS_PENDING);} if(!strcmp(kind,"pending")){assert(f->env && f->child); assert(bender_equals(bender_table_get(f->env,bender_ckeywordv("wire")),bender_wrap_integer(77))); assert(bender_fiber_status(f->child)==BENDER_STATUS_NEW); assert(bender_checktype(f->last_value,BENDER_NIL));} if(!strcmp(kind,"pending")) {assert(f->stacktop-f->stackstart==2); assert(bender_equals(f->data[f->stackstart], b[0]==204 ? bender_wrap_nil() : bender_wrap_integer(123))); assert(bender_equals(f->data[f->stackstart+1], b[0]==204 ? bender_wrap_nil() : bender_wrap_integer(456)));} if(f->stacktop>f->stackstart) printf(" arg=%s",bender_formatc("%v",f->data[f->stackstart]));puts("");} bender_restore(&st);if(s){printf("reject %s %s\n",kind,bender_formatc("%v",st.payload));free(b);bender_deinit();return 2;}free(b); }
 bender_deinit();return 0;}

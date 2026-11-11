/* AI-authored actual emitted N1 length guards; matching private runtime ABI. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include NATIVE_LENGTH_C
static BenderFuncDef *definition(const BenderNativeCode *code){
 BenderFuncDef *d=bender_funcdef_alloc();d->slotcount=code->slotcount;d->arity=code->arity;d->min_arity=code->min_arity;d->max_arity=code->max_arity;d->flags=code->flags;d->bytecode_length=code->length;d->bytecode=bender_malloc((size_t)code->length*sizeof(uint32_t));memcpy(d->bytecode,code->words,(size_t)code->length*sizeof(uint32_t));assert(!bender_verify(d));assert(bender_native_matches(d,code));return d;
}
static BenderFiber *frame(const BenderNativeCode *code,BenderFuncDef **def){
 *def=definition(code);BenderFunction *fn=bender_thunk(*def);Bender arg=bender_wrap_nil();BenderFiber *f=bender_fiber(fn,64,code->arity,code->arity?&arg:NULL);bender_gcroot(bender_wrap_fiber(f));return f;
}
static int callback_count;
static size_t length_hook(void *p,size_t n){(void)p;(void)n;callback_count++;return 17;}
static const BenderAbstractType hooked={.name="n1-length-hook",.length=length_hook};
static void check(const BenderNativeCode *code,uint64_t *retired,Bender input,int expect,int refused){
 BenderFuncDef *d;BenderFiber *f=frame(code,&d);uint32_t word=d->bytecode[0];int dst=(word>>8)&255,src=word>>16;Bender *s=f->data+f->frame;
 assert(src<d->slotcount);s[src]=input;Bender sentinel=bender_wrap_integer(1234567);if(dst!=src)s[dst]=sentinel;
 uint64_t before=retired[0];uint32_t *pc=d->bytecode;BenderNativeStep result=code->execute(f,d,&pc);assert(result==BENDER_NATIVE_VM);
 if(refused){assert(pc==d->bytecode);assert(bender_equals(s[dst],dst==src?input:sentinel));assert(retired[0]==before);}
 else{assert(pc==d->bytecode+1);assert(bender_checkint(s[dst]) && bender_unwrap_integer(s[dst])==expect);assert(retired[0]==before+1);}
 const uint8_t *overflow=code==&nx_201_code?nx_201_retired_overflow:code==&nx_202_code?nx_202_retired_overflow:nx_203_retired_overflow;
 for(int i=0;i<code->length;i++)assert(!overflow[i]);
 bender_gcunroot(bender_wrap_fiber(f));
}
int main(void){
 assert(!bender_init());bender_vm.quantum=0;
 Bender values[16];int expected[16],n=0;
 #define ADD(x,k) do{values[n]=(x);expected[n++]=(k);}while(0)
 ADD(bender_cstringv(""),0);ADD(bender_cstringv("abc"),3);
 ADD(bender_csymbolv(""),0);ADD(bender_csymbolv("abc"),3);
 ADD(bender_ckeywordv(""),0);ADD(bender_ckeywordv("abc"),3);
 ADD(bender_wrap_array(bender_array(0)),0);ADD(bender_wrap_array(bender_array_n((Bender[]){bender_wrap_true(),bender_wrap_nil()},2)),2);
 ADD(bender_wrap_buffer(bender_buffer(0)),0);BenderBuffer *buf=bender_buffer(0);bender_buffer_push_cstring(buf,"abc");ADD(bender_wrap_buffer(buf),3);
 ADD(bender_wrap_tuple(bender_tuple_n(NULL,0)),0);ADD(bender_wrap_tuple(bender_tuple_n((Bender[]){bender_wrap_true()},1)),1);
 BenderKV *st=bender_struct_begin(0);ADD(bender_wrap_struct(bender_struct_end(st)),0);st=bender_struct_begin(1);bender_struct_put(st,bender_ckeywordv("x"),bender_wrap_true());ADD(bender_wrap_struct(bender_struct_end(st)),1);
 ADD(bender_wrap_table(bender_table(0)),0);BenderTable *tab=bender_table(2);bender_table_put(tab,bender_ckeywordv("x"),bender_wrap_true());ADD(bender_wrap_table(tab),1);
 assert(n==16);
 for(int i=0;i<n;i++){bender_gcroot(values[i]);check(&nx_201_code,nx_201_retired,values[i],expected[i],0);check(&nx_202_code,nx_202_retired,values[i],expected[i],0);check(&nx_203_code,nx_203_retired,values[i],expected[i],0);}
 assert((nx_203_code.words[0]>>16)==300 && nx_203_code.slotcount>=301);
 Bender unsupported[]={bender_wrap_nil(),bender_wrap_true(),bender_wrap_integer(42),bender_wrap_abstract(bender_abstract(&hooked,1))};
 for(size_t i=0;i<sizeof unsupported/sizeof *unsupported;i++){check(&nx_201_code,nx_201_retired,unsupported[i],0,1);check(&nx_202_code,nx_202_retired,unsupported[i],0,1);}
 assert(callback_count==0);assert(nx_204_code.length==22);
 /* Exact useful-region threshold transition: LEN makes PC0 useful, whereas
  * trailing starts with fewer than three operations remain excluded. */
 for(int pc=0;pc<nx_204_code.length;pc++)assert(!!bender_native_region_allowed(&nx_204_code,pc)==(pc<=18));
 assert(!bender_native_region_allowed(&nx_204_code,22));
 /* Live alias mutations must be observed; no cached counts. */
 BenderArray *array=bender_array(0);Bender arr=bender_wrap_array(array);bender_gcroot(arr);check(&nx_201_code,nx_201_retired,arr,0,0);bender_array_push(array,bender_wrap_nil());check(&nx_201_code,nx_201_retired,arr,1,0);array->count=0;check(&nx_201_code,nx_201_retired,arr,0,0);
 BenderBuffer *livebuf=bender_buffer(0);Bender buffer=bender_wrap_buffer(livebuf);bender_gcroot(buffer);check(&nx_201_code,nx_201_retired,buffer,0,0);bender_buffer_push_cstring(livebuf,"growth");check(&nx_201_code,nx_201_retired,buffer,6,0);livebuf->count=1;check(&nx_201_code,nx_201_retired,buffer,1,0);
 BenderTable *live=bender_table(0),*proto=bender_table(0);Bender table=bender_wrap_table(live);bender_gcroot(table);live->proto=proto;bender_table_put(proto,bender_ckeywordv("inherited"),bender_wrap_true());check(&nx_201_code,nx_201_retired,table,0,0);bender_table_put(live,bender_ckeywordv("own"),bender_wrap_true());check(&nx_201_code,nx_201_retired,table,1,0);bender_table_put(live,bender_ckeywordv("own"),bender_wrap_nil());check(&nx_201_code,nx_201_retired,table,0,0);assert(proto->count==1);
 bender_deinit();puts("AI-authored actual emitted builtin LEN tests passed");return 0;
}

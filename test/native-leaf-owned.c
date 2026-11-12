/* AI-authored bounded FULL/NARROW owned-page retention witness.
 * No GC policy changes. At most 1024 padding objects per class, kept live
 * until metadata is captured. Run separate processes for lazy/preexisting. */
#include <bender.h>
#include "state.h"
#include "gc.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static BenderFiber *target;
static unsigned entries, success, checks;
static int topology;
static Bender saved_original;
static BenderFuncDef *saved_def;
static BenderFiber *top_fiber;
static BenderCFunction active_key;

static Bender k1(int32_t n,Bender *v) {(void)n;(void)v;return bender_wrap_nil();}
static Bender k2(int32_t n,Bender *v) {(void)n;(void)v;return bender_wrap_nil();}
static void metadata(const char *label,void *obj) {
 uint32_t owner=0;int mixed=0,old=0;
 int slab=bender_gc_page_info(obj,&owner,&mixed,&old);
 printf("%s slab=%d owner=%u mixed=%d old=%d\n",label,slab,owner,mixed,old);
}
static int owned(void *obj) {
 uint32_t owner=0;int mixed=0,old=0;
 return bender_gc_page_info(obj,&owner,&mixed,&old) && owner==target->gc_owner && !mixed;
}
static Bender install(int32_t n,Bender *argv) {
 (void)n;(void)argv;++entries;
 target=bender_vm.gc_alloc_ctx?bender_vm.gc_alloc_ctx:bender_vm.fiber;
 assert(target && target->proc && !target->heap_strict);
 printf("mode=%d alloc-ctx=%d proc=1 fiber-owner=%u strict=%d\n",bender_gc_scoped_mode(),!!bender_vm.gc_alloc_ctx,target->gc_owner,target->heap_strict);
 BenderArray *padding=bender_array(2048);bender_gcroot(bender_wrap_array(padding));
 Bender original=bender_wrap_nil();
 for(int i=0;i<1024;i++) {
  BenderTable *t=bender_table(4);bender_array_push(padding,bender_wrap_table(t));
  original=bender_wrap_function(bender_thunk_delay(bender_wrap_integer(55)));
  if(owned(t)&&owned(bender_unwrap_function(original))&&owned(bender_unwrap_function(original)->def)) break;
  bender_array_push(padding,original);
 }
 metadata("original-live",bender_unwrap_function(original));
 metadata("definition-live",bender_unwrap_function(original)->def);
 assert(bender_native_leaf_install(k2,original));++success;
 metadata("authority-live",bender_vm.native_leaf_originals);
 saved_original=original; saved_def=bender_unwrap_function(original)->def;
 active_key=k2;
 topology=owned(bender_unwrap_function(original)) && owned(saved_def) &&
   (getenv("PREEXISTING") || owned(bender_vm.native_leaf_originals));
 size_t count=0;
 for(size_t i=0;i<bender_vm.root_count;i++)
  if(bender_equals(bender_vm.roots[i],bender_wrap_table(bender_vm.native_leaf_originals)))count++;
 printf("topology=%d table-root-membership=%zu install-success=%u\n",topology,count,success);
 assert(count==1);
 bender_gcunroot(bender_wrap_array(padding));
 assert(bender_equals(bender_native_leaf_original(k2),original));++checks;
 fflush(stdout);return bender_wrap_nil();
}
static Bender verify(int32_t n,Bender *argv) {
 (void)n;(void)argv;
 assert(entries==1&&success==1);
 /* Expected live authority is accessed only as the behavior under test;
  * fatal ASan protects this operation against reclaimed storage. */
 Bender original=bender_native_leaf_original(active_key);
 assert(bender_checktype(original,BENDER_FUNCTION) && bender_equals(original,saved_original));
 assert(bender_unwrap_function(original)->def==saved_def);
 assert(saved_def->bytecode_length>0 && saved_def->arity==0);
 assert(bender_unwrap_integer(bender_call(bender_unwrap_function(original),0,NULL))==55);
 ++checks;return bender_wrap_nil();
}
static Bender install_top(int32_t n,Bender *argv) {
 (void)n;(void)argv;
 top_fiber=bender_vm.fiber;assert(top_fiber&&top_fiber->gc_owner&&!top_fiber->proc);
 saved_original=bender_wrap_function(bender_thunk_delay(bender_wrap_integer(55)));
 saved_def=bender_unwrap_function(saved_original)->def;active_key=k1;
 assert(bender_native_leaf_install(active_key,saved_original));
 metadata("top-original-live",bender_unwrap_function(saved_original));
 metadata("top-table-live",bender_vm.native_leaf_originals);
 return bender_wrap_nil();
}
static Bender scoped(int32_t n,Bender *argv) {
 (void)n;(void)argv;assert(target&&entries==1&&success==1);
 for(int i=0;i<20;i++) { bender_collect_fiber_minor(target); verify(0,NULL); }
 return bender_wrap_nil();
}
int main(void) {
 bender_init();BenderTable *env=bender_core_env(NULL);bender_gcroot(bender_wrap_table(env));
 if(getenv("TOPLEVEL")) {
  bender_def(env,"install-top",bender_wrap_cfunction(install_top),NULL);
  Bender out;assert(!bender_dostring(env,"(do (install-top) :settled)","top-owned",&out));
  assert(bender_equals(out,bender_ckeywordv("settled")));
  bender_gcroot(bender_wrap_fiber(top_fiber));
  for(int i=0;i<20;i++) bender_collect_fiber_minor(top_fiber);
  bender_collect();
  Bender got=bender_native_leaf_original(k1),value;
  assert(bender_equals(got,saved_original));
  assert(!bender_pcall(bender_unwrap_function(got),0,NULL,&value,NULL));
  assert(bender_unwrap_integer(value)==55);
  puts("ordinary completed top-level owned fiber: passed");bender_deinit();return 0;
 }
 if(getenv("PREEXISTING")) {
  Bender first=bender_wrap_function(bender_thunk_delay(bender_wrap_integer(1)));
  assert(bender_native_leaf_install(k1,first));
  if(getenv("AGED")) { for(int i=0;i<8;i++) bender_collect_minor(); }
  metadata("preexisting-live",bender_vm.native_leaf_originals);
 }
 bender_def(env,"install-owned",bender_wrap_cfunction(install),NULL);
 bender_def(env,"verify-owned",bender_wrap_cfunction(verify),NULL);
 bender_def(env,"collect-owned",bender_wrap_cfunction(scoped),NULL);
 Bender out;
 const char *script="(do (def ready (ev/thread-chan 2)) (def done (ev/thread-chan 2)) "
  "(def p (proc/spawn-local (fn [] (install-owned) (ev/give ready :ready) "
  "(proc/recv) (ev/give done :dead)))) (assert (= :ready (ev/take ready))) "
  "(verify-owned) (collect-owned) (proc/send p :go) (assert (= :dead (ev/take done))) "
  "(ev/sleep 0.01) (assert (not (proc/alive? p))) (gccollect) (verify-owned) :settled)";
 assert(!bender_dostring(env,script,"owned-retention",&out));
 assert(bender_equals(out,bender_ckeywordv("settled"))&&entries==1&&success==1&&checks==23);
 printf("owned-retention settled topology=%d checks=%u\n",topology,checks);fflush(stdout);
 bender_deinit();return topology?0:77;
}

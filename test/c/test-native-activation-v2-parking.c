/* AI-authored independent review probes. */
#define main original_main
#include "test-native-activation-v2.c"
#undef main
int main(void) {
 bender_init(); definition.bytecode_length=3;
 for(int n=0;n<10000;n++) { BenderTryState s; if(bender_try(&s)==BENDER_SIGNAL_OK) { if(n&1) bender_panic("ordinary"); } bender_restore(&s); assert(!bender_vm.native_v2_recovery); }
 BenderNativeActivationV2 a={0},b={0}; BenderNativeInvocationV2 i,j;
 BenderNativeObservationV2 o=observation(); BenderFiber f={0};
 o.fiber=&f; o.owner=bender_native_activation_v2_fiber_id(&f);
 assert(bender_native_activation_v2_begin(&a,&i,&o));
 (void)bender_native_activation_v2_suspend(&i,&o);
 assert(bender_native_activation_v2_begin(&b,&j,&o));
 (void)bender_native_activation_v2_suspend(&j,&o);
 bender_native_activation_v2_switch(&f,0);
 bender_native_activation_v2_abandon(&b);
 bender_native_activation_v2_switch(&f,1);
 assert(a.running && !a.parked && b.phase==NV2_ABANDONED);
 bender_native_activation_v2_switch(&f,0);
 bender_native_activation_v2_abandon(&a);
 bender_native_activation_v2_switch(&f,1);
 bender_deinit(); puts("independent zero-state and parked descendant probes PASS");
 return 0;
}

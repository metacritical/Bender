/* AI-authored test-build-only seam hooks; never production flags. */
#include <bender.h>
void known_test_gate(BenderFiber *,int,int);
#define BENDER_NATIVE_PRIVATE_GATE_HOOK(F,S,P) known_test_gate((F),(S),(P))

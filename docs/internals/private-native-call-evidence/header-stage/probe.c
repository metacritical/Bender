#include <bender.h>
#include <bender-native-private.h>
int main(void) { BenderNativePrivateContext c; return sizeof(c) < BENDER_NATIVE_PRIVATE_ABI_VERSION; }

/* AI-authored exact captured-state admission; not a general SET_UPVALUE capability. */
#ifndef BENDER_NATIVE_CAPTURED_STATE_H
#define BENDER_NATIVE_CAPTURED_STATE_H
int bender_native_captured_state_matches(const BenderFuncDef *d, const BenderNativeCode *n);
int bender_native_captured_numeric_matches(const BenderFuncDef *d, const BenderNativeCode *n);
#endif

/* AI-authored private interface for non-allocating calls in linked executors.
 * 0: original VM call owns all effects; -1: the original call poll parked;
 * 1: the effect happened once and the result is in *out. */
#ifndef BENDER_NATIVE_FILL_PRIMITIVE_H
#define BENDER_NATIVE_FILL_PRIMITIVE_H

int bender_native_rng_draw(BenderFiber *, Bender, int32_t, const Bender *, Bender *);
int bender_native_f64_append(BenderFiber *, Bender, int32_t, const Bender *, Bender *);

#endif

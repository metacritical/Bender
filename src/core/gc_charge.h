/* AI-authored: charge the collection-trigger counters for a birth that a
 * native fast path proved unnecessary (see gc_charge.c). */
#ifndef BENDER_GC_CHARGE_H
#define BENDER_GC_CHARGE_H

#include <stddef.h>

void bender_gc_charge_birth(size_t size);

#endif

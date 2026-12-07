/* AI-authored: memory reclamation at minor collections (gc_minor_reclaim.c). */
#ifndef BENDER_GC_MINOR_RECLAIM_H
#define BENDER_GC_MINOR_RECLAIM_H

#include <stddef.h>
#include <stdint.h>

/* Around every minor-mode sweep (global minor, scoped fiber minor, strict
 * process collection). `begin` clears weak references to the objects the
 * sweep will free and lets the sweep release them at once; `end` returns the
 * slab pages the sweep emptied to the arena. only_owner is the sweep's owner
 * filter (0 for a global minor). */
void bender_gc_minor_sweep_begin(uint32_t only_owner);
void bender_gc_minor_sweep_end(void);

/* Weak container registry: every weak table and weak array of this VM, so a
 * minor can clear weak entries without walking the fiber census. Called at
 * the birth (allocation) and the deinit of a weak container. */
void bender_gc_weak_born(void *mem);
void bender_gc_weak_dead(void *mem);
/* VM teardown: drop the registry storage. */
void bender_gc_weak_registry_free(void);

/* Major collections: count the slab pages the trim pass keeps listed. */
void bender_gc_minor_pages_reset(size_t listed);

/* Promotion pacing: bytes on pages a global minor just aged to old; whether
 * the old generation has grown enough since the last major that the next
 * global minor should be a major instead; the major's own bookkeeping. */
void bender_gc_promoted(size_t bytes);
int bender_gc_promotion_due(void);
void bender_gc_major_done(void);

#endif

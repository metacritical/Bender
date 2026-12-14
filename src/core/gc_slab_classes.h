/* AI-authored: the slab size-class count, in a dependency-free header so the
 * nursery-pages metadata (gc_nursery_pages.h), which must stay usable without
 * gc.h, sizes its per-class arrays from the same constant. The class table
 * itself is in gc_internal.h; BenderFiber.young_top and nursery_cur_listed
 * in the public header use a literal checked there by a static assertion. */
#ifndef BENDER_GC_SLAB_CLASSES_H
#define BENDER_GC_SLAB_CLASSES_H
#define BENDER_SLAB_NCLASSES 9
#endif

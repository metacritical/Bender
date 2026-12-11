/* AI-authored: C-layout engine shared by ffi/defstruct and records.
 * See docs/internals/records-design.md section 11.
 * SPDX-License-Identifier: MIT */

#ifndef BENDER_RECORD_LAYOUT_H
#define BENDER_RECORD_LAYOUT_H

#include <stddef.h>
#include <stdint.h>

/* One field of a layout: its storage size and alignment in bytes. */
typedef struct {
    size_t size;
    size_t align;
} BenderLayoutField;

/* Compute a C struct layout by the align-up walk (no packing): every field
 * starts at the next multiple of its alignment, and the total size rounds
 * up to the largest alignment. Fills offsets[0..n-1], *size and *align.
 * Returns 0 on success, or -1 if a field has alignment 0 or the layout
 * would overflow (outputs are then unspecified). An empty layout has size
 * 0 and alignment 1. Alignments need not be powers of two (ffi struct
 * descriptors already are; the walk uses remainders, as the original
 * boot.ben loop did, so results are identical for every input). */
int bender_layout_compute(const BenderLayoutField *fields, int32_t n,
                          size_t *offsets, size_t *size, size_t *align);

#endif

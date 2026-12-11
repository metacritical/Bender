/* AI-authored opt-in array backing-store ownership seam. */
#ifndef BENDER_ARRAY_CELLS_H
#define BENDER_ARRAY_CELLS_H
#if defined(BENDER_ARRAY_CELLS) && BENDER_ARRAY_CELLS
void *bender_array_cells_alloc(size_t count);
void *bender_array_cells_resize(void *data, size_t oldbytes, size_t bytes);
void bender_array_cells_free(void *data);
void bender_array_cells_clear(void);
#else
#define bender_array_cells_alloc(n) array_allocate(sizeof(Bender), (n))
#define bender_array_cells_resize(p, old, n) bender_realloc((p), (n))
#define bender_array_cells_free(p) bender_free(p)
#define bender_array_cells_clear() ((void) 0)
#endif

/* AI-authored: inline small-array storage (docs/internals/inline-small-arrays.md).
 * An array created with 1..BENDER_ARRAY_INLINE_MAX elements of capacity keeps
 * them in its own GC object, right after the header, and `data` points there.
 * BENDER_ARRAY_FLAG_INLINE (an array-only gc.flags bit) marks that state: such
 * `data` is never freed or reallocated. Growth past the inline capacity moves
 * the elements to a separate buffer and clears the flag (the inline tail then
 * stays unused until the object dies). Native code may cache `data` as before:
 * it stays valid until the next growth, exactly like a separate buffer.
 * BENDER_ARRAY_INLINE_MAX=0 builds arrays the old way (differential tests). */
#ifndef BENDER_ARRAY_INLINE_MAX
#define BENDER_ARRAY_INLINE_MAX 8
#endif
#define BENDER_ARRAY_FLAG_INLINE 0x20000
typedef struct {
    BenderArray array;
    Bender values[1];
} BenderArrayInline;
#define BENDER_ARRAY_INLINE_OFFSET offsetof(BenderArrayInline, values)
#define bender_array_is_inline(a) (((a)->gc.flags & BENDER_ARRAY_FLAG_INLINE) != 0)
/* Every gc.flags bit that marks in-object element storage. The default-off
 * fixed inline8 layout (BENDER_EXPERIMENTAL_ARRAY_INLINE8, util.h) keeps its
 * own bit, 0x10000, so the two layouts coexist; growth spills either one. */
#ifdef BENDER_EXPERIMENTAL_ARRAY_INLINE8
#define BENDER_ARRAY_FLAGS_IN_OBJECT (BENDER_ARRAY_FLAG_INLINE | BENDER_ARRAY_FLAG_INLINE8)
#else
#define BENDER_ARRAY_FLAGS_IN_OBJECT BENDER_ARRAY_FLAG_INLINE
#endif
#endif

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
#endif

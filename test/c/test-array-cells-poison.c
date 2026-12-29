/* AI-authored free-cell poison, including the last cell on a page. */
#include "../../src/core/bender-features.h"
#include <assert.h>
#include <stdlib.h>
#include <sanitizer/asan_interface.h>
#include ARRAY_CELLS_AMALGAMATION
int main(void) {
    setenv("BENDER_ARRAY_CELLS", "1", 1);
    assert(!bender_init());
    /* A full page's worth of each class, then drain it completely. */
    for (int count = 1; count <= 8; count *= 2) {
        void *cells[2100];
        for (int i = 0; i < 2100; i++) cells[i] = bender_array_cells_alloc(count);
        for (int i = 0; i < 2100; i++) {
            bender_array_cells_free(cells[i]);
            assert(__asan_address_is_poisoned(cells[i]));
        }
        for (int i = 0; i < 2100; i++) assert(__asan_address_is_poisoned(cells[i]));
        void *next = bender_array_cells_alloc(count);
        assert(!__asan_address_is_poisoned(next));
        bender_array_cells_free(next);
        assert(__asan_address_is_poisoned(next));
    }
    bender_deinit();
    return 0;
}

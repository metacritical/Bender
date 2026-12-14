/* AI-authored helper library for test/fixtures/gc-gen-native-mkscr.ben: a
 * struct-by-value FFI target whose first field is a string. */
#include <string.h>

typedef struct {
    const char *s;
    int n;
} GenMkscrPair;

int gen_mkscr_len_sum(GenMkscrPair p) {
    return (int) strlen(p.s) + p.n;
}

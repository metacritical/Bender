/* AI-authored, testable validation of one private model filename component. */
#ifndef BENDER_LINALG_ANE_STAGE_NAME_H
#define BENDER_LINALG_ANE_STAGE_NAME_H
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

enum { ANE_STAGE_NAME_CAPACITY = 195 };

static inline bool ane_stage_name(const char *name) {
    static const char hex[] = "0123456789abcdefABCDEF";
    if (!name) return false;
    size_t length = 0;
    while (length < ANE_STAGE_NAME_CAPACITY && name[length]) ++length;
    if (length > 0 && length <= 128) return strspn(name, hex) == length;
    /* macOS 26.6: three 64-digit hashes, not one literal hex string. */
    return length == 194 && name[64] == '_' && name[129] == '_' &&
           strspn(name, hex) == 64 && strspn(name + 65, hex) == 64 && strspn(name + 130, hex) == 64;
}
#endif

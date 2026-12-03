/* AI-authored bare integer conversions for the Bender-value formatter. */
#ifndef BENDER_PP_INTEGER_H
#define BENDER_PP_INTEGER_H

#ifndef BENDER_AMALG
#include <bender.h>
#endif

enum PPIntegerMode {
    PP_INT_NONE, PP_INT_SIGNED, PP_INT_UNSIGNED, PP_INT_HEX, PP_INT_UPPER_HEX, PP_INT_OCTAL
};

static enum PPIntegerMode pp_integer_mode(char spec) {
    switch (spec) {
        case 'd': case 'i': return PP_INT_SIGNED;
        case 'u': return PP_INT_UNSIGNED;
        case 'x': return PP_INT_HEX;
        case 'X': return PP_INT_UPPER_HEX;
        case 'o': return PP_INT_OCTAL;
        default: return PP_INT_NONE;
    }
}

static void pp_integer_append(BenderBuffer *buf, enum PPIntegerMode mode,
                              int32_t arg, const Bender *argv) {
    uint8_t bytes[23]; /* ceil(64 / 3) octal digits, or signed decimal with sign */
    uint8_t *end = bytes + sizeof(bytes), *p = end;
    int negative = 0;
    uint64_t magnitude;
    if (mode == PP_INT_SIGNED) {
        int64_t n = bender_getinteger64(argv, arg);
        negative = n < 0;
        /* Unsigned negation also works for INT64_MIN. */
        magnitude = negative ? 0 - (uint64_t)n : (uint64_t)n;
    } else {
        magnitude = bender_getuinteger64(argv, arg);
    }
    if (mode == PP_INT_HEX || mode == PP_INT_UPPER_HEX) {
        const char *digits = mode == PP_INT_UPPER_HEX ? "0123456789ABCDEF" : "0123456789abcdef";
        do {
            *--p = (uint8_t)digits[magnitude & 15];
            magnitude >>= 4;
        } while (magnitude);
    } else if (mode == PP_INT_OCTAL) {
        do {
            *--p = (uint8_t)('0' + (magnitude & 7));
            magnitude >>= 3;
        } while (magnitude);
    } else {
        static const char pairs[] =
            "00010203040506070809" "10111213141516171819"
            "20212223242526272829" "30313233343536373839"
            "40414243444546474849" "50515253545556575859"
            "60616263646566676869" "70717273747576777879"
            "80818283848586878889" "90919293949596979899";
        while (magnitude >= 100) {
            unsigned pair = 2 * (unsigned)(magnitude % 100);
            magnitude /= 100;
            *--p = (uint8_t)pairs[pair + 1];
            *--p = (uint8_t)pairs[pair];
        }
        if (magnitude >= 10) *--p = (uint8_t)pairs[2 * magnitude + 1];
        *--p = magnitude >= 10 ? (uint8_t)pairs[2 * magnitude] : (uint8_t)('0' + magnitude);
    }
    if (negative) *--p = '-';
    bender_buffer_push_bytes(buf, p, (int32_t)(end - p));
}
#endif

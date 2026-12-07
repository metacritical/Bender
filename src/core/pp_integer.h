/* AI-authored bare integer conversions for the Bender-value formatter. */
#ifndef BENDER_PP_INTEGER_H
#define BENDER_PP_INTEGER_H

#ifndef BENDER_AMALG
#include <bender.h>
#endif
#include <string.h>

/* AI-authored: push the literal run at `s` (up to the next '%' or `end`)
 * and return where it stopped. A run that fits the capacity is copied at
 * once, exactly what byte-at-a-time pushes do when they cannot grow or
 * fail; otherwise one byte is pushed as before (growth, limits and a
 * fixed-capacity buffer's partial writes stay byte-for-byte the same). */
static const char *pp_push_literal(BenderBuffer *b, const char *s, const char *end) {
    const char *run = s;
    while (run < end && *run != '%') run++;
    int32_t runlen = (int32_t)(run - s);
    if ((int64_t) b->count + runlen <= b->capacity) {
        memcpy(b->data + b->count, s, (size_t) runlen);
        b->count += runlen;
        return run;
    }
    bender_buffer_push_u8(b, (uint8_t) *s);
    return s + 1;
}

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
        /* AI-authored: the number case of bender_getinteger64 inline (the
         * same range predicate); every other value takes the call. */
        Bender x = argv[arg];
        int64_t n;
        if (bender_checktype(x, BENDER_NUMBER) &&
                bender_checkint64range(bender_unwrap_number(x)))
            n = (int64_t) bender_unwrap_number(x);
        else
            n = bender_getinteger64(argv, arg);
        negative = n < 0;
        /* Unsigned negation also works for INT64_MIN. */
        magnitude = negative ? 0 - (uint64_t)n : (uint64_t)n;
    } else {
        Bender x = argv[arg];
        if (bender_checktype(x, BENDER_NUMBER) &&
                bender_checkuint64range(bender_unwrap_number(x)))
            magnitude = (uint64_t) bender_unwrap_number(x);
        else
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
    int32_t len = (int32_t)(end - p);
    /* AI-authored: bender_buffer_push_bytes without the call when the
     * digits fit the capacity (no growth, no error possible). */
    if ((int64_t) buf->count + len <= buf->capacity) {
        uint8_t *dst = buf->data + buf->count;
        for (int32_t i = 0; i < len; i++) dst[i] = p[i];
        buf->count += len;
    } else {
        bender_buffer_push_bytes(buf, p, len);
    }
}
#endif

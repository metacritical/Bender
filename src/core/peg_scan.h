/* Scan a compiled PEG without replaying pure failures at every byte.
 * Private to peg.c; all state belongs to one PegCall. AI-authored by
 * OpenAI GPT-6.3 Astra. */
#ifndef BENDER_PEG_SCAN_H
#define BENDER_PEG_SCAN_H

typedef enum {
    PEG_SCAN_ONE,
    PEG_SCAN_FIND_ALL,
    PEG_SCAN_REPLACE_ALL
} PegScanMode;

typedef struct {
    int32_t cursor, start, end; /* Input byte indices; match is [start, end). */
    int overlap;
    int32_t width;
    const uint8_t *literal; /* Width zero: filter only, then run peg_rule. */
    const uint8_t *delimiter;
    int require_content;
    const uint64_t *masks;
    uint64_t starts, ends, active;
} PegScan;

/* Each byte of each alternative gets one bit, even for shared subrules.
 * Bound the traversal separately: unary sequences can be cyclic and DAGs
 * can have many more paths than opcodes. */
typedef struct {
    const uint32_t *code;
    const uint32_t *atoms[64];
    uint32_t count, bits, visits;
} PegScanBuilder;

static int peg_scan_arm(PegScanBuilder *b, const uint32_t *rule, int32_t depth) {
    if (depth <= 0 || ++b->visits > 128 || b->bits == 64) return 0;
    uint32_t width;
    switch (*rule) {
        case RULE_SEQUENCE:
            if (!rule[1] || rule[1] > 64 - b->bits) return 0;
            /* Charge even tail children. A conservative rejection leaves
             * the interpreter responsible for its exact down1 behavior. */
            for (uint32_t i = 0; i < rule[1]; i++)
                if (!peg_scan_arm(b, b->code + rule[2 + i], depth - 1)) return 0;
            return 1;
        case RULE_LITERAL:
            width = rule[1];
            break;
        case RULE_SET:
        case RULE_RANGE:
            width = 1;
            break;
        default:
            return 0;
    }
    if (!width || width > 64 - b->bits) return 0;
    b->atoms[b->count++] = rule;
    b->bits += width;
    return 1;
}

static int peg_scan_build(PegScan *scan, PegCall *c, const uint32_t *rule, int32_t depth) {
    int choice = *rule == RULE_CHOICE;
    uint32_t arms = choice ? rule[1] : 1;
    if (!arms || arms > 64) return 0;
    if (choice) depth--;
    if (depth > 16) depth = 16;
    PegScanBuilder b;
    b.code = c->s.bytecode;
    b.count = b.bits = b.visits = 0;
    uint64_t starts = 0;
    uint32_t width = 0;
    for (uint32_t i = 0; i < arms; i++) {
        const uint32_t *arm = choice ? b.code + rule[2 + i] : rule;
        uint32_t base = b.bits;
        if (!peg_scan_arm(&b, arm, depth)) return 0;
        if (i && b.bits - base != width) return 0;
        width = b.bits - base;
        starts |= UINT64_C(1) << base;
    }

    /* No accepted rule can observe or resize the call's pinned scratch
     * buffer. Its realloc-backed storage is aligned and its count stays 0. */
    bender_buffer_ensure(c->s.scratch, 256 * sizeof(uint64_t), 1);
    uint64_t *masks = (uint64_t *)(void *) c->s.scratch->data;
    memset(masks, 0, 256 * sizeof(uint64_t));
    uint64_t bit = 1;
    for (uint32_t i = 0; i < b.count; i++) {
        const uint32_t *atom = b.atoms[i];
        if (*atom == RULE_LITERAL) {
            const uint8_t *bytes = (const uint8_t *)(atom + 2);
            for (uint32_t j = 0; j < atom[1]; j++, bit <<= 1)
                masks[bytes[j]] |= bit;
        } else {
            if (*atom == RULE_SET) {
                for (uint32_t j = 0; j < 256; j++)
                    if (atom[1 + (j >> 5)] & (UINT32_C(1) << (j & 31))) masks[j] |= bit;
            } else {
                uint32_t hi = (atom[1] >> 16) & 255;
                for (uint32_t j = atom[1] & 255; j <= hi; j++) masks[j] |= bit;
            }
            bit <<= 1;
        }
    }
    scan->width = (int32_t) width;
    scan->masks = masks;
    scan->starts = starts;
    scan->ends = starts << (width - 1);
    return 1;
}

/* A pure (if-not delimiter 1) consumes exactly one non-delimiter byte.
 * Test the children individually: sharing rules is optional, and even an
 * otherwise equivalent capture would require the interpreter. */
static int peg_scan_except(const uint32_t *code, const uint32_t *part, uint8_t byte) {
    if (part[0] != RULE_IFNOT) return 0;
    const uint32_t *excluded = code + part[1], *step = code + part[2];
    return excluded[0] == RULE_LITERAL && excluded[1] == 1 &&
           *(const uint8_t *)(excluded + 2) == byte &&
           step[0] == RULE_NCHAR && step[1] == 1;
}

static void peg_scan_delimited(PegScan *scan, const uint32_t *code) {
    uint32_t n = code[1];
    if (n != 3 && n != 4) return;
    const uint32_t *end = code + code[n + 1], *run = code + code[n];
    if (end[0] != RULE_LITERAL || end[1] != 1 ||
            run[0] != RULE_BETWEEN || run[1] > 1 || run[2] != UINT32_MAX) return;
    const uint8_t *delimiter = (const uint8_t *)(end + 2);
    if (!peg_scan_except(code, code + run[3], *delimiter)) return;
    if (n == 4 && (run[1] || !peg_scan_except(code, code + code[3], *delimiter))) return;
    scan->delimiter = delimiter;
    scan->require_content = n == 4 || run[1];
}

static PegScan peg_scan_init(PegCall *c, PegScanMode mode) {
    PegScan scan = {0};
    scan.cursor = c->start;
    scan.overlap = mode == PEG_SCAN_FIND_ALL;
    int32_t remaining = c->bytes.len - c->start;
    if (mode == PEG_SCAN_ONE || !remaining) return scan;
    const uint32_t *rule = c->s.bytecode;
    int32_t depth = c->s.depth;

    /* Deleting a run of pure nonempty matches deletes exactly the same
     * bytes as deleting the matches individually. Empty matches contribute
     * nothing ONLY for this constant replacement. Require a complete plan
     * for the child, or interpret the original repetition unchanged. */
    if (mode == PEG_SCAN_REPLACE_ALL && *rule == RULE_BETWEEN &&
            rule[1] == 0 && rule[2] == UINT32_MAX && depth > 1 &&
            bender_checktype(c->subst, BENDER_STRING) &&
            !bender_string_length(bender_unwrap_string(c->subst))) {
        rule = c->s.bytecode + rule[3];
        depth--;
    }

    if (*rule == RULE_LITERAL) {
        if (!rule[1] || rule[1] > INT32_MAX) return scan;
        if (rule[1] == 1 || rule[1] > 64 || remaining < 128) {
            scan.literal = (const uint8_t *)(rule + 2);
            scan.width = (int32_t) rule[1];
            return scan;
        }
    }
    /* Amortize the 256-entry table over a sufficiently long input. */
    /* An exception in a substitution callback unwinds past the normal
     * working-set cleanup. Keep those calls on the small scratch buffer. */
    if (remaining >= 128 && (mode == PEG_SCAN_FIND_ALL || bender_checktype(c->subst, BENDER_STRING)) &&
            (*rule == RULE_LITERAL || *rule == RULE_SEQUENCE ||
                             *rule == RULE_CHOICE || *rule == RULE_SET || *rule == RULE_RANGE) &&
            peg_scan_build(&scan, c, rule, depth)) return scan;

    /* A failed first literal cannot reach the rest of this sequence.
     * Check the entry down1 and never look through any earlier effects. */
    if (rule == c->s.bytecode && *rule == RULE_SEQUENCE && depth > 1 && rule[1]) {
        const uint32_t *first = rule + rule[2];
        if (*first == RULE_LITERAL && first[1]) {
            scan.literal = (const uint8_t *)(first + 2);
            if (mode == PEG_SCAN_REPLACE_ALL && first[1] == 1 && depth > 3)
                peg_scan_delimited(&scan, rule);
        }
    }
    return scan;
}

/* Shift-And: each active bit represents a matching prefix ending at the
 * current byte. OR-ing every start bit also makes shifts across alternative
 * boundaries harmless. Equal widths imply equal starts for simultaneous
 * hits; we report just one. No input following a replacement is cached. */
static int peg_scan_next(PegScan *scan, PegCall *c) {
    const uint8_t *text = c->bytes.bytes;
    int32_t len = c->bytes.len;
    int32_t i = scan->cursor;
    if (scan->masks) {
        uint64_t active = scan->active;
        while (i < len) {
            active = ((active << 1) | scan->starts) & scan->masks[text[i++]];
            if (active & scan->ends) {
                scan->start = i - scan->width;
                scan->end = scan->cursor = i;
                scan->active = scan->overlap ? active : 0;
                return 1;
            }
        }
        return 0;
    }

    while (i < len) {
        if (scan->literal) {
            int32_t n = len - i;
            if (scan->width > n) return 0;
            if (scan->width) n -= scan->width - 1;
            const uint8_t *hit = memchr(text + i, scan->literal[0], (size_t) n);
            if (!hit) return 0;
            i = (int32_t)(hit - text);
        }
        if (scan->delimiter) {
            const uint8_t *end = memchr(text + i + 1, *scan->delimiter, (size_t)(len - i - 1));
            /* No later opening byte can have a closing byte either. */
            if (!end) return 0;
            if (scan->require_content && end == text + i + 1) {
                i++;
                continue;
            }
            scan->end = (int32_t)(end - text) + 1;
        } else if (scan->width) {
            if (scan->width > 1 && memcmp(text + i, scan->literal, (size_t) scan->width)) {
                i++;
                continue;
            }
            scan->end = i + scan->width;
        } else {
            peg_call_reset(c);
            const uint8_t *result = peg_rule(&c->s, c->s.bytecode, text + i);
            if (!result) {
                i++;
                continue;
            }
            scan->end = (int32_t)(result - text);
        }
        scan->start = i;
        scan->cursor = (scan->overlap || i == scan->end) ? i + 1 : scan->end;
        return 1;
    }
    return 0;
}

#endif

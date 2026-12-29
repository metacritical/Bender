/* AI-authored: hot bytecode shapes for a subsequent launch of the same
 * Mach-O image. No file access, managed addresses, values or machine code.
 * The only effect of a match is to shorten warmup after the usual proof. */
#ifndef BENDER_JIT_FEEDBACK_H
#define BENDER_JIT_FEEDBACK_H
#if defined(BENDER_JIT_IMAGE) && defined(BENDER_AUTO_JIT_MAC) && \
    defined(BENDER_JIT_LOOP_PROBE) && !defined(AJ_USE_C) && !defined(BENDER_NO_PGO)
#include <mach-o/dyld.h>
#include <mach-o/loader.h>

enum { AJ_PROFILE_MAX = 32 };
typedef struct {
    unsigned kind, slots, arity, n;
    uint32_t words[AJ_OPS + 1];
} AJFeedback;
static AJFeedback aj_feedback[AJ_PROFILE_MAX];
static unsigned aj_feedback_count, aj_feedback_uses;
static uint64_t aj_seeded_entries;
/* Calls is the winning publisher's immutable warmup count. Only a profile
 * match can publish at one. Count the execution after the machine call,
 * including on a worker different from the publisher. */
_Static_assert(AJ_EARLY > 1 && AJ_HOT > 1, "distinguish ordinary warmup");
static inline void aj_record_seeded(unsigned calls) {
    if (calls == 1) AJ_COUNT(aj_seeded_entries);
}
static int aj_feedback_rejected, aj_feedback_training;
static char aj_feedback_id[36];

static int aj_image_id(void) {
    const struct mach_header_64 *h = (const struct mach_header_64 *)_dyld_get_image_header(0);
    if (!h || h->magic != MH_MAGIC_64 || h->filetype != MH_EXECUTE) return 0;
    const unsigned char *pos = (const unsigned char *)(h + 1);
    size_t left = h->sizeofcmds;
    for (uint32_t i = 0; i < h->ncmds && left >= sizeof(struct load_command); ++i) {
        const struct load_command *cmd = (const struct load_command *)pos;
        if (cmd->cmdsize < sizeof(*cmd) || cmd->cmdsize > left) return 0;
        if (cmd->cmd == LC_UUID && cmd->cmdsize == sizeof(struct uuid_command)) {
            const struct uuid_command *id = (const struct uuid_command *)pos;
            memcpy(aj_feedback_id, "J1:", 3);
            for (unsigned j = 0; j < 16; ++j)
                snprintf(aj_feedback_id + 3 + j * 2, 3, "%02x", (unsigned)id->uuid[j]);
            return 1;
        }
        pos += cmd->cmdsize;
        left -= cmd->cmdsize;
    }
    return 0;
}

static int aj_read_hex(const char **text, unsigned digits, uint32_t *out) {
    uint32_t acc = 0;
    for (unsigned i = 0; i < digits; ++i) {
        unsigned char c = **text;
        if (c >= '0' && c <= '9') acc = (acc << 4) | (c - '0');
        else if (c >= 'a' && c <= 'f') acc = (acc << 4) | (c - 'a' + 10);
        else return 0;
        ++*text;
    }
    *out = acc;
    return 1;
}

static int aj_parse_feedback(const char *s) {
    if (strncmp(s, aj_feedback_id, 35)) return 0;
    s += 35;
    unsigned count = 0;
    while (*s != '.') {
        if (*s++ != ':' || count == AJ_PROFILE_MAX) return 0;
        AJFeedback *p = aj_feedback + count++;
        if (!aj_read_hex(&s, 2, &p->kind) || p->kind > 3 ||
            !aj_read_hex(&s, 2, &p->slots) || !p->slots || p->slots > 64 ||
            !aj_read_hex(&s, 2, &p->arity) || p->arity > p->slots ||
            !aj_read_hex(&s, 2, &p->n) || !p->n || p->n > AJ_OPS) return 0;
        for (unsigned i = 0; i <= p->n; ++i)
            if (!aj_read_hex(&s, 8, &p->words[i])) return 0;
        for (unsigned i = 0; i + 1 < count; ++i)
            if (!memcmp(aj_feedback + i, p, sizeof(*p))) return 0;
    }
    if (s[1]) return 0;
    aj_feedback_count = count; /* Publish only a complete, bounded input. */
    return 1;
}

static void aj_write_shape(unsigned kind, unsigned slots, unsigned arity,
                           unsigned n, const uint32_t *w) {
    fprintf(stderr, ":%02x%02x%02x%02x", kind, slots, arity, n);
    for (unsigned j = 0; j <= n; ++j) fprintf(stderr, "%08x", w[j]);
}

/* Include only release-published training plans. A worker still compiling
 * when the process exits need not contribute an observation. */
static void aj_feedback_dump(void);
static void aj_feedback_start(void) {
    const char *train = getenv("BENDER_JIT_TRAIN");
    const char *profile = getenv("BENDER_JIT_PROFILE");
    int training = train && !strcmp(train, "1");
    if (!training && !profile) return;
    if ((training && profile) || !aj_image_id() ||
        (profile && !aj_parse_feedback(profile))) aj_feedback_rejected = 1;
    else if (training) aj_feedback_training = 1;
    if (aj_reporting || aj_feedback_training) atexit(aj_feedback_dump);
}

static int aj_hot(unsigned calls, unsigned threshold, unsigned kind, unsigned slots,
                  unsigned arity, unsigned n, const uint32_t *w) {
    if (calls >= threshold) return 1;
    if (calls != 1) return 0;
    for (unsigned i = 0; i < aj_feedback_count; ++i) {
        const AJFeedback *p = aj_feedback + i;
        if (p->kind == kind && p->slots == slots && p->arity == arity && n == p->n &&
            !memcmp(w, p->words, (n + 1) * sizeof(*w))) {
            if (aj_reporting) AJ_COUNT(aj_feedback_uses);
            return 1;
        }
    }
    return 0;
}
#define AJ_HAS_FEEDBACK 1
#else
#define aj_record_seeded(calls) ((void)0)
#define aj_feedback_start() ((void)0)
#define aj_hot(calls, threshold, kind, slots, arity, n, words) ((calls) >= (threshold))
#endif
#endif

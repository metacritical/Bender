/* AI-authored Stage 1 training. Keep a value snapshot with each observation:
 * weak FuncDefs can be gone or their addresses reused by dump time. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "gc.h"
#include "util.h"
#endif
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#if defined(__APPLE__) || defined(__linux__)
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

enum {
    WPO_LENGTH_HITS,
    WPO_LENGTH_MIN,
    WPO_LENGTH_MAX,
    WPO_LENGTH_MIN_HITS,
    WPO_LENGTH_STRIDE,
    WPO_LENGTH_UNKNOWN = -1
};

static int wpo_is_indexed_read(uint32_t word) {
    uint32_t op = word & 0xff;
    return op == JOP_GET || op == JOP_GET_INDEX || op == JOP_IN || op == JOP_IN_IMMEDIATE;
}

static void wpo_start(int vm_only) {
    bender_profile_start();
    bender_vm.profile_wpo = vm_only ? 2 : 1;
#ifdef BENDER_NATIVE_EXECUTORS
    bender_native_gate_refresh();
#endif
}

void bender_profile_wpo_start(void) {
    const char *mode = getenv("BENDER_WPO_TRAIN_VM");
    wpo_start(mode && !strcmp(mode, "1"));
}

/* The shared development launcher has no AOT executors and defers JIT
 * binding until it knows this is not a training run.
 * AI-authored by OpenAI GPT-6.2 Astra. */
void bender_profile_shared_dev_start(void) {
    wpo_start(1);
}

/* Hold one writer lock per source through VM teardown/publication. A failed
 * or interrupted run releases it at process exit; the next launch can retry.
 * The lock name is outside the epoch pruner's namespace.
 * AI-authored by OpenAI GPT-6.2 Astra. */
int bender_profile_shared_dev_reserve(const char *dir, const char *scope) {
#if defined(__APPLE__) || defined(__linux__)
    char path[4096];
    int len = snprintf(path, sizeof(path), "%s/shared-dev-%s.lock", dir, scope);
    if (len < 0 || (size_t)len >= sizeof(path)) return 0;
    int fd = open(path, O_CREAT | O_WRONLY | O_CLOEXEC | O_NONBLOCK | O_NOFOLLOW, 0600);
    if (fd < 0) return 0;
    struct stat st;
    if (fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && flock(fd, LOCK_EX | LOCK_NB) == 0)
        return 1;
    close(fd);
#else
    (void)dir;
    (void)scope;
#endif
    return 0;
}

void bender_profile_wpo_snapshot(BenderTable *entry, const BenderFuncDef *def) {
    BenderArray *words = bender_array(def->bytecode_length);
    bender_gcroot(bender_wrap_array(words));
    for (int32_t pc = 0; pc < def->bytecode_length; ++pc)
        bender_array_push(words, bender_wrap_number(def->bytecode[pc]));
    bender_table_put_raw(entry, bender_ckeywordv("wpo-words"), bender_wrap_array(words));
    bender_gcunroot(bender_wrap_array(words));
    /* Preallocate only for definitions that have indexed read sites. */
    for (int32_t pc = 0; pc < def->bytecode_length; ++pc) {
        if (!wpo_is_indexed_read(def->bytecode[pc])) continue;
        int32_t slots = WPO_LENGTH_STRIDE * def->bytecode_length;
        BenderArray *sizes = bender_array(slots);
        bender_gcroot(bender_wrap_array(sizes));
        for (int32_t i = 0; i < slots; ++i)
            bender_array_push(sizes, bender_wrap_integer(0));
        bender_table_put_raw(entry, bender_ckeywordv("wpo-lengths"), bender_wrap_array(sizes));
        bender_gcunroot(bender_wrap_array(sizes));
        break;
    }
}

/* No getter, callback, allocation, payload pointer or borrowed reference.
 * Count attempts before the access, including invalid indices. */
void bender_profile_wpo_read(BenderArray *sizes, int32_t pc, uint32_t word, Bender receiver) {
    if (pc < 0 || pc >= sizes->count / WPO_LENGTH_STRIDE || !wpo_is_indexed_read(word)) return;
    int32_t length;
    Bender *row = sizes->data + WPO_LENGTH_STRIDE * pc;
    switch (bender_type(receiver)) {
        case BENDER_ARRAY: length = bender_unwrap_array(receiver)->count; break;
        case BENDER_TUPLE: length = bender_tuple_length(bender_unwrap_tuple(receiver)); break;
        case BENDER_BUFFER: length = bender_unwrap_buffer(receiver)->count; break;
        case BENDER_STRING:
        case BENDER_KEYWORD:
        case BENDER_SYMBOL: length = bender_string_length(bender_unwrap_string(receiver)); break;
        default:
            row[WPO_LENGTH_MIN_HITS] = bender_wrap_integer(WPO_LENGTH_UNKNOWN);
            return;
    }
    int32_t hits = bender_unwrap_integer(row[WPO_LENGTH_HITS]);
    int32_t lo = bender_unwrap_integer(row[WPO_LENGTH_MIN]);
    int32_t hi = bender_unwrap_integer(row[WPO_LENGTH_MAX]);
    int32_t lo_hits = bender_unwrap_integer(row[WPO_LENGTH_MIN_HITS]);
    /* In an exact row the two lengths are the extrema, so only the count
     * of the lower bin needs its own slot. A third length or any unknown
     * attempt permanently invalidates the distribution, but not the range. */
    if (lo_hits != WPO_LENGTH_UNKNOWN) {
        if (length <= 0 || hits >= INT32_MAX - 1 ||
                (lo != hi && length != lo && length != hi)) {
            row[WPO_LENGTH_MIN_HITS] = bender_wrap_integer(WPO_LENGTH_UNKNOWN);
        } else if (!hits || length < lo) {
            row[WPO_LENGTH_MIN_HITS] = bender_wrap_integer(1);
        } else if (length == lo) {
            row[WPO_LENGTH_MIN_HITS] = bender_wrap_integer(lo_hits + 1);
        }
    }
    if (hits < INT32_MAX) row[WPO_LENGTH_HITS] = bender_wrap_integer(hits + 1);
    if (!hits || length < lo) row[WPO_LENGTH_MIN] = bender_wrap_integer(length);
    if (!hits || length > hi) row[WPO_LENGTH_MAX] = bender_wrap_integer(length);
}

void bender_profile_wpo_export(BenderTable *info, BenderTable *entry) {
    Bender words = bender_table_get(entry, bender_ckeywordv("wpo-words"));
    if (bender_checktype(words, BENDER_ARRAY)) {
        bender_table_put(info, bender_ckeywordv("wpo-words"), words);
        bender_table_put(info, bender_ckeywordv("wpo-training"),
                         bender_ckeywordv(bender_vm.profile_wpo == 2 ? "vm" : "mixed"));
        Bender raw = bender_table_get(entry, bender_ckeywordv("wpo-lengths"));
        if (!bender_checktype(raw, BENDER_ARRAY)) return;
        BenderArray *sizes = bender_unwrap_array(raw);
        BenderArray *rows = bender_array(0);
        bender_gcroot(bender_wrap_array(rows));
        BenderArray *distributions = bender_array(0);
        bender_gcroot(bender_wrap_array(distributions));
        for (int32_t i = 0; i < sizes->count; i += WPO_LENGTH_STRIDE) {
            const Bender *stats = sizes->data + i;
            int32_t pc = i / WPO_LENGTH_STRIDE;
            int32_t hits = bender_unwrap_integer(stats[WPO_LENGTH_HITS]);
            int32_t lo_hits = bender_unwrap_integer(stats[WPO_LENGTH_MIN_HITS]);
            if (hits) {
                BenderArray *row = bender_array(4);
                bender_gcroot(bender_wrap_array(row));
                bender_array_push(row, bender_wrap_integer(pc));
                bender_array_push(row, stats[WPO_LENGTH_HITS]);
                bender_array_push(row, stats[WPO_LENGTH_MIN]);
                bender_array_push(row, stats[WPO_LENGTH_MAX]);
                bender_array_push(rows, bender_wrap_array(row));
                bender_gcunroot(bender_wrap_array(row));
            }
            if (lo_hits) {
                /* Exact bins follow the existing [pc hits lo hi] row's
                 * length order. An open site can also have no range row. */
                int open = lo_hits == WPO_LENGTH_UNKNOWN;
                BenderArray *row = bender_array(open ? 2 : 3);
                bender_gcroot(bender_wrap_array(row));
                bender_array_push(row, bender_wrap_integer(pc));
                if (open) {
                    bender_array_push(row, bender_ckeywordv("open"));
                } else {
                    bender_array_push(row, stats[WPO_LENGTH_MIN_HITS]);
                    bender_array_push(row, bender_wrap_integer(hits - lo_hits));
                }
                bender_array_push(distributions, bender_wrap_array(row));
                bender_gcunroot(bender_wrap_array(row));
            }
        }
        bender_table_put(info, bender_ckeywordv("wpo-lengths"), bender_wrap_array(rows));
        bender_gcunroot(bender_wrap_array(rows));
        if (distributions->count)
            bender_table_put(info, bender_ckeywordv("wpo-length-distribution"),
                             bender_wrap_array(distributions));
        bender_gcunroot(bender_wrap_array(distributions));
    }
}

/* Bind the companion workload to the actual dump, including its final LF.
 * Same non-security content check as boot's aot-fnv64. */
uint64_t bender_profile_wpo_checksum(const BenderBuffer *buf) {
    uint64_t h = UINT64_C(14695981039346656037);
    for (int32_t i = 0; i < buf->count; ++i)
        h = (h ^ buf->data[i]) * UINT64_C(1099511628211);
    return (h ^ 10u) * UINT64_C(1099511628211);
}

void bender_profile_wpo_record(BenderTable *rec) {
    char text[32];
    snprintf(text, sizeof(text), "%llu", (unsigned long long)bender_vm.profile_wpo_checksum);
    bender_table_put(rec, bender_ckeywordv("wpo-checksum"), bender_cstringv(text));
}

/* AI-authored bounded VM/native boundary diagnostics. This deliberately
 * groups identical source locations. Never use it as a callee identity,
 * edge frequency, proof of type, or evidence that a guard succeeded. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "gc.h"
#include "native_registry_internal.h"
#include "vm_op_labels.h"
#endif
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#if defined(BENDER_NATIVE_EXECUTORS) && (!defined(BENDER_NATIVE_TELEMETRY) || BENDER_NATIVE_TELEMETRY)
enum { WORK_SITE_CAP = 16384, WORK_SITE_PROBES = 32 };
typedef struct {
    uint32_t pc, word, words;
    int32_t line, column;
    uint32_t source_len, name_len;
    uint32_t source_hash, name_hash;
    char source[256], name[80];
    uint64_t counts[BENDER_WORK_SITE_COUNT];
} WorkSite;

struct BenderWorkSites {
    WorkSite sites[WORK_SITE_CAP];
    uint64_t dropped, truncated;
    uint64_t prior_allocations, prior_bytes;
    uint64_t allocations[BENDER_MEMORY_ARRAY_WEAK + 1];
    uint64_t bytes[BENDER_MEMORY_ARRAY_WEAK + 1];
    char path[4096];
};

int bender_native_work_sites(const char *path) {
    if (!path || !*path || !strcmp(path, "-") || !bender_native_work_counting ||
            bender_vm.work_sites || strlen(path) > 4096 - sizeof(".sites.json")) return 0;
    struct BenderWorkSites *s = calloc(1, sizeof(*s));
    if (!s) return 0;
    s->prior_allocations = bender_vm.work_allocations;
    s->prior_bytes = bender_vm.work_alloc_bytes;
    strcpy(s->path, path);
    strcat(s->path, ".sites.json");
    bender_vm.work_sites = s;
    return 1;
}

static void work_site_add(struct BenderWorkSites *s, uint64_t *value, uint64_t delta) {
    if (UINT64_MAX - *value >= delta) *value += delta;
    else s->dropped = UINT64_MAX;
}

void bender_work_site_alloc(int kind, size_t bytes) {
    struct BenderWorkSites *s = bender_vm.work_sites;
    if ((unsigned)kind > BENDER_MEMORY_ARRAY_WEAK) {
        work_site_add(s, &s->dropped, 1);
        return;
    }
    work_site_add(s, &s->allocations[kind], 1);
    work_site_add(s, &s->bytes[kind], bytes);
}

static int work_site_copy(char *out, size_t capacity, BenderString in) {
    size_t n = in ? (size_t)bender_string_length(in) : 0;
    size_t copied = n < capacity ? n : capacity - 1;
    if (copied) memcpy(out, in, copied);
    return copied != n;
}

void bender_native_work_event(BenderFuncDef *d, int32_t pc, int event) {
    if (!bender_vm.work_sites) return;
    if (d && d->bytecode && pc >= 0 && pc < d->bytecode_length &&
            (unsigned)event < BENDER_WORK_EVENT_COUNT)
        bender_work_site_tick(d, d->bytecode + pc, event);
    else work_site_add(bender_vm.work_sites, &bender_vm.work_sites->dropped, 1);
}

void bender_work_site_tick(BenderFuncDef *d, const uint32_t *pc, int event) {
    struct BenderWorkSites *s = bender_vm.work_sites;
    /* Only the current live frame supplies a PC. Nothing GC-owned is saved. */
    if (!d || !d->bytecode || !pc || d->bytecode_length <= 0 ||
            (uintptr_t)pc < (uintptr_t)d->bytecode ||
            ((uintptr_t)pc - (uintptr_t)d->bytecode) / sizeof(*pc) >= (size_t)d->bytecode_length) {
        work_site_add(s, &s->dropped, 1);
        return;
    }
    uint32_t k = (uint32_t)(pc - d->bytecode);
    int32_t line = d->sourcemap ? d->sourcemap[k].line : -1;
    int32_t column = d->sourcemap ? d->sourcemap[k].column : -1;
    uint32_t hash = k * 2654435761u + (uint32_t)line * 97u + *pc * 31u +
                    (uint32_t)d->bytecode_length * 73u;
    uint32_t name_hash = d->name ? (uint32_t)bender_string_hash(d->name) : 0;
    uint32_t source_hash = d->source ? (uint32_t)bender_string_hash(d->source) : 0;
    hash ^= name_hash ^ source_hash;
    size_t nn = d->name ? (size_t)bender_string_length(d->name) : 0;
    size_t ns = d->source ? (size_t)bender_string_length(d->source) : 0;
    for (unsigned i = 0; i < WORK_SITE_PROBES; i++) {
        WorkSite *row = s->sites + ((hash + i) & (WORK_SITE_CAP - 1));
        if (!row->words) {
            row->pc = k;
            row->word = *pc;
            row->words = (uint32_t)d->bytecode_length;
            row->line = line;
            row->column = column;
            row->name_len = (uint32_t)nn;
            row->source_len = (uint32_t)ns;
            row->name_hash = name_hash;
            row->source_hash = source_hash;
            int cut = work_site_copy(row->name, sizeof(row->name), d->name);
            cut |= work_site_copy(row->source, sizeof(row->source), d->source);
            if (cut) s->truncated++;
        } else if (row->pc != k || row->word != *pc || row->line != line ||
                row->column != column || row->words != (uint32_t)d->bytecode_length ||
                row->name_len != nn || row->source_len != ns ||
                row->name_hash != name_hash || row->source_hash != source_hash ||
                (nn && memcmp(d->name, row->name, nn < sizeof(row->name) ? nn : sizeof(row->name) - 1)) ||
                (ns && memcmp(d->source, row->source, ns < sizeof(row->source) ? ns : sizeof(row->source) - 1)))
            continue;
        work_site_add(s, &row->counts[event], 1);
        return;
    }
    work_site_add(s, &s->dropped, 1);
}

static void work_site_string(FILE *out, const char *label, size_t length, size_t capacity) {
    fputc('"', out);
    for (size_t i = 0; i < length && i < capacity - 1; ++i) {
        unsigned char c = (unsigned char)label[i];
        if (c < 32 || c > 126 || c == '"' || c == '\\') fprintf(out, "\\u%04x", (unsigned)c);
        else fputc(c, out);
    }
    fputc('"', out);
}

void bender_work_site_finish(void) {
    struct BenderWorkSites *s = bender_vm.work_sites;
    if (!s) return;
    bender_vm.work_sites = NULL;
    FILE *out = fopen(s->path, "w");
    if (!out) {
        fprintf(stderr, "work sites: cannot open %s\n", s->path);
        free(s);
        return;
    }
#define WORK_SITE_NAME(op) #op,
    static const char *const ops[] = { VM_OP_LIST(WORK_SITE_NAME) };
#undef WORK_SITE_NAME
    fprintf(out, "{\"schema\":1,\"dropped\":%" PRIu64 ",\"truncated\":%" PRIu64
            ",\"prior_allocations\":%" PRIu64 ",\"prior_bytes\":%" PRIu64
            ",\"allocations\":[", s->dropped, s->truncated, s->prior_allocations, s->prior_bytes);
    const char *sep = "";
    for (unsigned k = 0; k <= BENDER_MEMORY_ARRAY_WEAK; k++) {
        if (!s->allocations[k]) continue;
        fprintf(out, "%s{\"kind\":%u,\"count\":%" PRIu64 ",\"bytes\":%" PRIu64 "}",
                sep, k, s->allocations[k], s->bytes[k]);
        sep = ",";
    }
    fprintf(out, "],\"sites\":[");
    sep = "";
    for (unsigned i = 0; i < WORK_SITE_CAP; i++) {
        WorkSite *r = s->sites + i;
        if (!r->words) continue;
        unsigned op = r->word & 0xff;
        fprintf(out, "%s\n{\"source\":", sep);
        work_site_string(out, r->source, r->source_len, sizeof(r->source));
        fprintf(out, ",\"name\":");
        work_site_string(out, r->name, r->name_len, sizeof(r->name));
        fprintf(out, ",\"line\":%d,\"column\":%d,\"pc\":%u,\"word\":%u,\"words\":%u,"
                "\"op\":\"%s\",\"dispatches\":%" PRIu64 ",\"entries\":%" PRIu64
                ",\"exits\":%" PRIu64 ",\"interrupts\":%" PRIu64
                ",\"labels\":%" PRIu64 ",\"boundaries\":%" PRIu64
                ",\"number_misses\":%" PRIu64 ",\"int32_misses\":%" PRIu64
                ",\"backedge_polls\":%" PRIu64 ",\"byte_reads\":%" PRIu64
                ",\"trained_read_hits\":%" PRIu64 ",\"trained_read_misses\":%" PRIu64
                ",\"inline_hits\":%" PRIu64 ",\"machine_hits\":%" PRIu64
                ",\"machine_misses\":%" PRIu64 ",\"span_hits\":%" PRIu64
                ",\"span_misses\":%" PRIu64 ",\"machine_recoveries\":%" PRIu64
                ",\"strip_ops\":%" PRIu64 ",\"helper_ops\":%" PRIu64
                ",\"helper_returns\":%" PRIu64 ",\"forward_hits\":%" PRIu64
                ",\"forward_misses\":%" PRIu64 "}",
                r->line, r->column, r->pc, r->word, r->words,
                op < sizeof(ops) / sizeof(*ops) ? ops[op] : "DEBUG",
                r->counts[BENDER_WORK_DISPATCH], r->counts[BENDER_WORK_ENTER],
                r->counts[BENDER_WORK_EXIT], r->counts[BENDER_WORK_INTERRUPT],
                r->counts[BENDER_WORK_LABEL], r->counts[BENDER_WORK_BOUNDARY],
                r->counts[BENDER_WORK_NUMBER_MISS], r->counts[BENDER_WORK_INT32_MISS],
                r->counts[BENDER_WORK_BACKEDGE_POLL], r->counts[BENDER_WORK_BYTE_READ],
                r->counts[BENDER_WORK_READ_HIT], r->counts[BENDER_WORK_READ_MISS],
                r->counts[BENDER_WORK_INLINE_HIT], r->counts[BENDER_WORK_MACHINE_HIT],
                r->counts[BENDER_WORK_MACHINE_MISS], r->counts[BENDER_WORK_SPAN_HIT],
                r->counts[BENDER_WORK_SPAN_MISS], r->counts[BENDER_WORK_MACHINE_RECOVER],
                r->counts[BENDER_WORK_STRIP_OP], r->counts[BENDER_WORK_HELPER_OP],
                r->counts[BENDER_WORK_HELPER_RETURN], r->counts[BENDER_WORK_FORWARD_HIT],
                r->counts[BENDER_WORK_FORWARD_MISS]);
        sep = ",";
    }
    fprintf(out, "]}\n");
    int failed = ferror(out);
    if (fclose(out) || failed) fprintf(stderr, "work sites: write failed %s\n", s->path);
    free(s);
}
#else
int bender_native_work_sites(const char *path) { (void)path; return 0; }
void bender_work_site_finish(void) {}
void bender_native_work_event(BenderFuncDef *d, int32_t pc, int event) {
    (void)d; (void)pc; (void)event;
}
void bender_work_site_tick(BenderFuncDef *d, const uint32_t *pc, int event) {
    (void)d; (void)pc; (void)event;
}
#endif

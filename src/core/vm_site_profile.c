/*
* Copyright (c) 2026 Calvin Rose
*
* Permission is hereby granted, free of charge, to any person obtaining a copy
* of this software and associated documentation files (the "Software"), to
* deal in the Software without restriction, including without limitation the
* rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
* sell copies of the Software, and to permit persons to whom the Software is
* furnished to do so, subject to the following conditions:
*
* The above copyright notice and this permission notice shall be included in
* all copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
* AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
* LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
* FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
* IN THE SOFTWARE.
*/

/* AI-authored extraction of the existing per-PC diagnostic profiler. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "superops.h"
#include "vm_site_profile.h"
#endif
#include <stdio.h>
#include <stdlib.h>
/* Diagnostic-only per-original-PC VM dispatch counts, separate from PGO.
 * Use an interpreter-only binary: native executor instructions are NOT
 * counted. Compile-disabled builds remove every hook; compile-enabled builds
 * additionally require BENDER_TTFX_SITE_PROFILE in the environment. The
 * bounded fixed table avoids allocations and GC at dispatch. State is
 * per-thread: workers have separate VM-local dumps, never a shared counter
 * stream. Out-of-range PCs and capacity overflow report dropped events. */
#ifdef BENDER_TTFX_SITE_PROFILE
#define BENDER_SITE_MAX_DEFS 4096
#define BENDER_SITE_MAX_PC 1024
#define BENDER_SITE_NAME_BYTES 192
#ifndef BENDER_SITE_COUNTER_MAX
#define BENDER_SITE_COUNTER_MAX UINT64_MAX
#endif
#include <inttypes.h>
typedef struct {
    uint64_t id;
    uint64_t fingerprint;
    int32_t words;
    uint8_t op[BENDER_SITE_MAX_PC];
    char source[BENDER_SITE_NAME_BYTES];
    char name[BENDER_SITE_NAME_BYTES];
    uint64_t total;
    uint64_t pc[BENDER_SITE_MAX_PC];
    uint64_t call[BENDER_SITE_MAX_PC];
} BenderSiteRow;
static BENDER_THREAD_LOCAL BenderSiteRow bender_site_rows[BENDER_SITE_MAX_DEFS];
static BENDER_THREAD_LOCAL size_t bender_site_count;
static BENDER_THREAD_LOCAL uint64_t bender_site_dropped;
static BENDER_THREAD_LOCAL int bender_site_enabled;
static BENDER_THREAD_LOCAL BenderSiteRow *bender_site_last;
static BENDER_THREAD_LOCAL uint64_t bender_site_last_id;
static BENDER_THREAD_LOCAL uint64_t bender_site_next_id;
uint64_t bender_site_profile_new_id(void) {
    if (bender_site_next_id == UINT64_MAX) return 0;
    return ++bender_site_next_id;
}
static void bender_site_saturate(uint64_t *counter) {
    if (*counter >= BENDER_SITE_COUNTER_MAX) {
        if (&bender_site_dropped != counter && bender_site_dropped < UINT64_MAX)
            ++bender_site_dropped;
    } else ++*counter;
}
static void bender_site_name(char *out, BenderString name) {
    if (!name) { out[0] = 0; return; }
    int32_t n = bender_string_length(name);
    if (n >= BENDER_SITE_NAME_BYTES) n = BENDER_SITE_NAME_BYTES - 1;
    for (int32_t i = 0; i < n; ++i) {
        unsigned char ch = name[i];
        out[i] = (ch >= 32 && ch < 127 && ch != ',' && ch != '\\') ? (char)ch : '_';
    }
    out[n] = 0;
}
static uint64_t bender_site_fingerprint(BenderFuncDef *def) {
    uint64_t hash = UINT64_C(14695981039346656037);
    for (int32_t i = 0; i < def->bytecode_length; ++i) {
        uint32_t word = def->bytecode[i];
        for (int j = 0; j < 4; ++j) {
            hash ^= word & 255u;
            hash *= UINT64_C(1099511628211);
            word >>= 8;
        }
    }
    return hash;
}
static BenderSiteRow *bender_site_row(BenderFuncDef *def) {
    uint64_t id = def->site_profile_id;
    /* Boot-image and unmarshaled defs bypass bender_funcdef_alloc. Assign
     * their identity at first execution; this thread owns the VM heap. */
    if (!id) {
        id = bender_site_profile_new_id();
        if (!id) { bender_site_saturate(&bender_site_dropped); return NULL; }
        def->site_profile_id = id;
    }
    if (id == bender_site_last_id) return bender_site_last;
    for (size_t i = 0; i < bender_site_count; ++i)
        if (bender_site_rows[i].id == id) {
            bender_site_last_id = id;
            return bender_site_last = &bender_site_rows[i];
        }
    if (bender_site_count == BENDER_SITE_MAX_DEFS) {
        bender_site_saturate(&bender_site_dropped);
        bender_site_last_id = id;
        return bender_site_last = NULL;
    }
    BenderSiteRow *row = &bender_site_rows[bender_site_count++];
    row->id = id;
    row->words = def->bytecode_length;
    row->fingerprint = bender_site_fingerprint(def);
    for (int32_t i = 0; i < row->words && i < BENDER_SITE_MAX_PC; ++i)
        row->op[i] = (uint8_t)def->bytecode[i];
    bender_site_name(row->source, def->source);
    bender_site_name(row->name, def->name);
    bender_site_last_id = id;
    return bender_site_last = row;
}
void bender_site_tick(BenderFunction *func, uint32_t *pc, int op_id) {
    if (!bender_site_enabled || !func || !func->def || !func->def->bytecode || op_id > 255) return;
    BenderFuncDef *def = func->def;
    ptrdiff_t offset = pc - def->bytecode;
    if (offset < 0 || offset >= def->bytecode_length || offset >= BENDER_SITE_MAX_PC) {
        bender_site_saturate(&bender_site_dropped);
        return;
    }
    BenderSiteRow *row = bender_site_row(def);
    if (!row) return;
    bender_site_saturate(&row->total);
    bender_site_saturate(&row->pc[offset]);
    if (op_id == JOP_CALL || op_id == JOP_TAILCALL || bender_superop_is_call_op(op_id))
        bender_site_saturate(&row->call[offset]);
}
static void bender_site_dump(void) {
    if (!bender_site_enabled) return;
    fprintf(stderr, "ttfx-site-profile defs=%zu dropped=%" PRIu64 "\n", bender_site_count, bender_site_dropped);
    for (size_t i = 0; i < bender_site_count; ++i) {
        BenderSiteRow *row = &bender_site_rows[i];
        if (!row->total) continue;
        fprintf(stderr, "site-def=%zu source=%s name=%s words=%d hash=%016" PRIx64 " total=%" PRIu64 "\n",
                i, row->source, row->name, row->words, row->fingerprint, row->total);
        for (int pc = 0; pc < row->words && pc < BENDER_SITE_MAX_PC; ++pc) {
            if (row->pc[pc]) fprintf(stderr, "site=%zu pc=%d op=%u count=%" PRIu64 " calls=%" PRIu64 "\n",
                i, pc, row->op[pc], row->pc[pc], row->call[pc]);
        }
    }
}
void bender_site_init(void) {
    bender_site_count = 0;
    bender_site_dropped = 0;
    bender_site_last = NULL;
    bender_site_last_id = 0;
    bender_site_enabled = getenv("BENDER_TTFX_SITE_PROFILE") != NULL;
}
void bender_site_deinit(void) {
    bender_site_dump();
    bender_site_enabled = 0;
}
#endif

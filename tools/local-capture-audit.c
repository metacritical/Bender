/* AI-authored Goose #12 measurement probe. Build against the matching Bender
 * header; load explicitly as a native module. This grants no rewrite authority. */
#include <bender.h>

#define CAPTURE_AUDIT_DEPTH 32
#define CAPTURE_AUDIT_DEFS 4096
#define CAPTURE_AUDIT_WORDS 65536
#define CAPTURE_AUDIT_MAPS 65536
#define CAPTURE_AUDIT_ENVS 16384
#define CAPTURE_AUDIT_SLOTS 256

enum CaptureUse {
    CAPTURE_READ = 1,
    CAPTURE_WRITE = 2,
    CAPTURE_DEBUG = 4,
    CAPTURE_CODE = CAPTURE_READ | CAPTURE_WRITE
};

typedef struct CaptureFrame CaptureFrame;

typedef struct {
    CaptureFrame *owner;
    uint8_t use;
} CaptureEdge;

struct CaptureFrame {
    const BenderFuncDef *def;
    CaptureEdge envs[CAPTURE_AUDIT_SLOTS];
    uint8_t uses[CAPTURE_AUDIT_SLOTS];
    int attached; /* Some reachable child descriptor can capture this frame. */
};

typedef struct {
    int definitions, words, maps, env_edges, closure_sites, reads, writes;
    int code_edges, debug_only_edges, unobserved_edges, forwarded_code_edges;
    int mask_bits, debug_only_bits, orphan_bits, orphan_bits_with_attachment;
} CaptureCounts;

/* Metadata is backed by real allocations (ordinary source compilation for
 * the census). These bounds and checks are for this scan, not a verifier. */
static const char *capture_preflight(CaptureCounts *counts, const BenderFuncDef *d, int depth) {
    if (!d || d->bytecode_length <= 0 || d->defs_length < 0 ||
            d->environments_length < 0 || d->symbolmap_length < 0 ||
            d->slotcount < 0 || !d->bytecode ||
            (d->defs_length && !d->defs) ||
            (d->environments_length && !d->environments) ||
            (d->symbolmap_length && !d->symbolmap) ||
            (!!d->closure_bitset != !!(d->flags & BENDER_FUNCDEF_FLAG_HASCLOBITSET)))
        return "metadata";
    if (d->native_code || d->native_verified ||
            (d->flags & (BENDER_FUNCDEF_FLAG_FFI_ALIAS | BENDER_FUNCDEF_FLAG_FFI_ALIAS_DECL)))
        return "native-context";
    if (depth >= CAPTURE_AUDIT_DEPTH || counts->definitions == CAPTURE_AUDIT_DEFS ||
            d->defs_length >= CAPTURE_AUDIT_DEFS || d->slotcount > CAPTURE_AUDIT_SLOTS ||
            d->environments_length > CAPTURE_AUDIT_SLOTS ||
            d->bytecode_length > CAPTURE_AUDIT_WORDS - counts->words ||
            d->symbolmap_length > CAPTURE_AUDIT_MAPS - counts->maps ||
            d->environments_length > CAPTURE_AUDIT_ENVS - counts->env_edges)
        return "limit";
    counts->definitions++;
    counts->words += d->bytecode_length;
    counts->maps += d->symbolmap_length;
    counts->env_edges += d->environments_length;
    return NULL;
}

static int capture_use(CaptureFrame *frame, uint32_t env, uint32_t slot, enum CaptureUse use) {
    if (env >= (uint32_t) frame->def->environments_length) return 0;
    CaptureEdge *edge = frame->envs + env;
    edge->use |= use;
    if (slot >= (uint32_t) edge->owner->def->slotcount) {
        /* The debugger bounds-checks slots and supplies nil. Keep the edge
         * conservatively even if this particular name's slot is out of range. */
        return use == CAPTURE_DEBUG;
    }
    edge->owner->uses[slot] |= use;
    return 1;
}

static const char *capture_scan_body(CaptureCounts *counts, CaptureFrame *frame, uint32_t *children) {
    const BenderFuncDef *d = frame->def;
    for (int32_t pc = 0; pc < d->bytecode_length; pc++) {
        uint32_t word = d->bytecode[pc];
        uint32_t op = word & 127; /* Breakpoint flag does not change operands. */
        if (op >= JOP_INSTRUCTION_COUNT) return "opcode";
        if (op == JOP_CLOSURE) {
            uint32_t child = word >> 16;
            if (child >= (uint32_t) d->defs_length) return "child-index";
            children[child / 32] |= UINT32_C(1) << (child % 32);
            counts->closure_sites++;
        } else if (op == JOP_LOAD_UPVALUE || op == JOP_SET_UPVALUE) {
            enum CaptureUse use = op == JOP_LOAD_UPVALUE ? CAPTURE_READ : CAPTURE_WRITE;
            if (!capture_use(frame, (word >> 16) & 255, word >> 24, use))
                return "upvalue-index";
            counts->reads += use == CAPTURE_READ;
            counts->writes += use == CAPTURE_WRITE;
        }
    }
    for (int32_t i = 0; i < d->symbolmap_length; i++) {
        const BenderSymbolMap *entry = d->symbolmap + i;
        if (entry->birth_pc == UINT32_MAX &&
                !capture_use(frame, entry->death_pc, entry->slot_index, CAPTURE_DEBUG))
            return "symbolmap-index";
    }
    return NULL;
}

static const char *capture_scan(CaptureCounts *counts, const BenderFuncDef *d,
                                CaptureFrame *parent, int depth) {
    const char *reason = capture_preflight(counts, d, depth);
    if (reason) return reason;
    if (!parent && d->environments_length) return "open-root";

    CaptureFrame frame = { .def = d };
    for (int32_t i = 0; i < d->environments_length; i++) {
        int32_t inherit = d->environments[i];
        if (inherit < -1 || inherit >= parent->def->environments_length)
            return "environment-index";
        if (inherit == -1) {
            frame.envs[i].owner = parent;
            parent->attached = 1;
        } else {
            frame.envs[i].owner = parent->envs[inherit].owner;
        }
    }

    uint32_t children[CAPTURE_AUDIT_DEFS / 32] = {0};
    reason = capture_scan_body(counts, &frame, children);
    if (reason) return reason;
    for (int32_t i = 0; i < d->defs_length; i++) {
        /* Tool-retained definitions without a closure instruction are outside
         * the measurement contract. Decline rather than calling them dead. */
        if (!(children[i / 32] & (UINT32_C(1) << (i % 32))))
            return "uninstantiated-definition";
        reason = capture_scan(counts, d->defs[i], &frame, depth + 1);
        if (reason) return reason;
    }

    for (int32_t i = 0; i < d->environments_length; i++) {
        uint8_t use = frame.envs[i].use;
        if (use & CAPTURE_CODE) counts->code_edges++;
        else if (use & CAPTURE_DEBUG) counts->debug_only_edges++;
        else counts->unobserved_edges++;
        int32_t inherit = d->environments[i];
        if (inherit >= 0) {
            counts->forwarded_code_edges += !!(use & CAPTURE_CODE);
            parent->envs[inherit].use |= use;
        }
    }
    if (d->closure_bitset) {
        for (int32_t slot = 0; slot < d->slotcount; slot++) {
            int kept = !!(d->closure_bitset[slot / 32] & (UINT32_C(1) << (slot % 32)));
            uint8_t use = frame.uses[slot];
            if (!kept && (use & CAPTURE_CODE)) return "missing-capture-bit";
            counts->mask_bits += kept;
            counts->debug_only_bits += kept && use == CAPTURE_DEBUG;
            counts->orphan_bits += kept && !use;
            counts->orphan_bits_with_attachment += kept && !use && frame.attached;
        }
    }
    return NULL;
}

static void capture_count(BenderTable *out, const char *name, int count) {
    bender_table_put(out, bender_ckeywordv(name), bender_wrap_integer(count));
}

static Bender capture_inspect(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 1);
    const BenderFuncDef *d = bender_getfunction(argv, 0)->def;
    CaptureCounts counts = {0};
    const char *reason = capture_scan(&counts, d, NULL, 0);

    /* Nothing in the scan allocates, invokes user code, or mutates the input.
     * Report allocation starts after all borrowed metadata pointers are done. */
    BenderTable *out = bender_table(16);
    Bender result = bender_wrap_table(out);
    bender_gcroot(result);
    if (reason) {
        bender_table_put(out, bender_ckeywordv("refused"), bender_ckeywordv(reason));
    } else {
        capture_count(out, "definitions", counts.definitions);
        capture_count(out, "words", counts.words);
        capture_count(out, "closure-sites", counts.closure_sites);
        capture_count(out, "env-edges", counts.env_edges);
        capture_count(out, "code-edges", counts.code_edges);
        capture_count(out, "debug-only-edges", counts.debug_only_edges);
        capture_count(out, "unobserved-edges", counts.unobserved_edges);
        capture_count(out, "forwarded-code-edges", counts.forwarded_code_edges);
        capture_count(out, "upvalue-reads", counts.reads);
        capture_count(out, "upvalue-writes", counts.writes);
        capture_count(out, "mask-bits", counts.mask_bits);
        capture_count(out, "debug-only-bits", counts.debug_only_bits);
        capture_count(out, "orphan-bits", counts.orphan_bits);
        capture_count(out, "orphan-bits-with-attachment", counts.orphan_bits_with_attachment);
    }
    bender_gcunroot(result);
    return result;
}

BENDER_MODULE_ENTRY(BenderTable *env) {
    static const BenderReg functions[] = {
        {"inspect", capture_inspect, "Report local closure capture counts for a closed source definition."},
        {NULL, NULL, NULL}
    };
    bender_cfuns(env, "local-capture-audit", functions);
}

/* A published WPO observation can shorten warmup, never supply executable
 * code, live types, or a VM pointer. Included by opted-in direct launchers.
 * AI-authored by OpenAI GPT-6.2 Astra. */
#ifndef BENDER_JIT_SHARED_PROFILE_H
#define BENDER_JIT_SHARED_PROFILE_H
#include <errno.h>
#include <sys/stat.h>

enum { AJ_SHARED_MAX = 32, AJ_SHARED_RAW_MAX = 8 * 1024 * 1024,
       AJ_SHARED_WORK_MAX = 5 * 1024 * 1024, AJ_SHARED_MAX_ARGS = 8 };
typedef struct {
    uint8_t source[4096], name[256];
    int32_t source_len, name_len, line, arity, length;
    unsigned codegen;
    uint32_t words[AJ_OPS + 1];
} AJSharedRecord;

/* Initialized once, before the VM entry hook is release-published. */
static AJSharedRecord aj_shared_records[AJ_SHARED_MAX];
static unsigned aj_shared_count, aj_shared_matches;
static uint64_t aj_shared_entries;
static pthread_once_t aj_shared_once = PTHREAD_ONCE_INIT;
static const char *aj_shared_epoch = "none";
static int aj_shared_rejected;

typedef struct {
    uint8_t *data;
    size_t size;
} AJSharedFile;
enum { AJ_SHARED_INVALID = -1, AJ_SHARED_MISSING, AJ_SHARED_OK };

static int aj_shared_read(const char *path, size_t limit, AJSharedFile *file) {
    /* O_NONBLOCK also applies before fstat: a replaced FIFO cannot stall
     * startup. Never fall back to following a symlink. */
    int flags = O_RDONLY | O_NONBLOCK;
#ifdef O_NOFOLLOW
    flags |= O_NOFOLLOW;
#elif defined(__linux__) && defined(__O_NOFOLLOW)
    flags |= __O_NOFOLLOW; /* strict C99 glibc */
#else
#error The shared JIT profile reader requires O_NOFOLLOW
#endif
#ifdef O_CLOEXEC
    flags |= O_CLOEXEC;
#endif
    int fd = open(path, flags);
    if (fd < 0) return errno == ENOENT ? AJ_SHARED_MISSING : AJ_SHARED_INVALID;
    struct stat before, after;
    int result = AJ_SHARED_INVALID;
    if (fstat(fd, &before) || !S_ISREG(before.st_mode) || before.st_size <= 0 ||
        (uintmax_t)before.st_size > limit) goto done;
    file->size = (size_t)before.st_size;
    file->data = malloc(file->size);
    if (!file->data) goto done;
    /* Both collector outputs end in LF. Pin this inode, check its length
     * and EOF, then bind the entire raw snapshot to the workload checksum. */
    for (size_t offset = 0; offset < file->size;) {
        ssize_t got = read(fd, file->data + offset, file->size - offset);
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0) goto done;
        offset += (size_t)got;
    }
    uint8_t extra;
    if (file->data[file->size - 1] != '\n' || read(fd, &extra, 1) != 0 ||
        fstat(fd, &after) || before.st_size != after.st_size ||
        before.st_mtime != after.st_mtime || before.st_ctime != after.st_ctime) goto done;
#if defined(__APPLE__)
    if (before.st_mtimespec.tv_nsec != after.st_mtimespec.tv_nsec ||
        before.st_ctimespec.tv_nsec != after.st_ctimespec.tv_nsec) goto done;
#elif defined(st_mtime)
    if (before.st_mtim.tv_nsec != after.st_mtim.tv_nsec ||
        before.st_ctim.tv_nsec != after.st_ctim.tv_nsec) goto done;
#endif
    result = AJ_SHARED_OK;
done:
    close(fd);
    return result;
}

/* Use the VM's reader for escaping, numbers and container syntax. Restrict
 * it to a single data value; the collector needs no reader macros. Bound
 * the transient parser stack, number of containers, and atom lengths. */
static int aj_shared_parse(BenderParser *p, AJSharedFile file, Bender *out) {
    unsigned containers = 0;
    int quoted = 0, escaped = 0;
    for (size_t i = 0; i < file.size; ++i) {
        uint8_t c = file.data[i];
        if (!c) return 0;
        if (quoted) {
            if (escaped) escaped = 0;
            else if (c == '\\') escaped = 1;
            else if (c == '"') quoted = 0;
        } else {
            if (c == '"') quoted = 1;
            else if (c == '[' || c == '{' || c == '(') {
                if (++containers > 65536) return 0;
            } else if (strchr("#'`~,;", c) || (c == '|' && !p->bufcount) ||
                       (c == '@' && !p->bufcount &&
                        (i + 1 == file.size || !strchr("[{\"", file.data[i + 1])))) {
                return 0;
            }
        }
        bender_parser_consume(p, c);
        if (p->error || p->pending > 1 || p->statecount > 32 || p->argcount > 131072 ||
            (!quoted && p->bufcount > 4096)) return 0;
    }
    if (bender_parser_status(p) != BENDER_PARSE_ROOT || p->pending != 1) return 0;
    *out = bender_parser_produce(p);
    return 1;
}

static int aj_shared_dictionary(Bender value) {
    return bender_checktype(value, BENDER_TABLE) || bender_checktype(value, BENDER_STRUCT);
}

static Bender aj_shared_field(Bender dict, const char *key) {
    return bender_get(dict, bender_ckeywordv(key));
}

static int aj_shared_string(Bender value, const char *text) {
    if (!bender_checktype(value, BENDER_STRING)) return 0;
    const uint8_t *s = bender_unwrap_string(value);
    size_t n = strlen(text);
    return n == (size_t)bender_string_length(s) && !memcmp(s, text, n);
}

static int aj_shared_integer(Bender value, int64_t lo, int64_t hi) {
    if (!bender_checktype(value, BENDER_NUMBER)) return 0;
    double x = bender_unwrap_number(value);
    return x >= (double)lo && x <= (double)hi && x == (double)(int64_t)x;
}

static int aj_shared_workload(Bender rec, AJSharedFile raw) {
    if (!aj_shared_dictionary(rec) ||
        !aj_shared_integer(aj_shared_field(rec, "version"), 1, 1) ||
        !bender_equals(aj_shared_field(rec, "source"), bender_ckeywordv("auto-pgo")) ||
        !bender_equals(aj_shared_field(rec, "replayable"), bender_wrap_true()) ||
        !aj_shared_string(aj_shared_field(rec, "source-hash"), BENDER_AOT_SRC_HASH) ||
        !aj_shared_string(aj_shared_field(rec, "path-tag"), BENDER_AOT_PATH_TAG)) return 0;
    uint64_t hash = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < raw.size; ++i)
        hash = (hash ^ raw.data[i]) * UINT64_C(1099511628211);
    char text[32];
    snprintf(text, sizeof text, "%llu", (unsigned long long)hash);
    return aj_shared_string(aj_shared_field(rec, "wpo-checksum"), text);
}

static const Bender *aj_shared_vector(Bender value, int32_t expected) {
    const Bender *items;
    int32_t size;
    return bender_indexed_view(value, &items, &size) && size == expected ? items : NULL;
}

static int aj_shared_project(const Bender *id, Bender info, AJSharedRecord *out) {
    Bender calls = aj_shared_field(info, "calls");
    if (!aj_shared_integer(calls, AJ_HOT, INT64_C(9007199254740991)) ||
        !bender_checktype(aj_shared_field(info, "sampled"), BENDER_NIL)) return 0;
    const Bender *sig = aj_shared_vector(aj_shared_field(info, "signatures"), 1);
    const Bender *pair = sig ? aj_shared_vector(sig[0], 2) : NULL;
    const Bender *tags, *words;
    int32_t arity, length;
    if (!pair || !bender_equals(pair[1], calls) ||
        !bender_indexed_view(pair[0], &tags, &arity) || !arity || arity > AJ_SHARED_MAX_ARGS ||
        !bender_indexed_view(aj_shared_field(info, "wpo-words"), &words, &length) ||
        length <= AJ_MIN_OPS || length > AJ_OPS + 1) return 0;
    Bender number = bender_ckeywordv("number");
    for (int32_t i = 0; i < arity; ++i)
        if (!bender_equals(tags[i], number)) return 0;
    for (int32_t i = 0; i < length; ++i) {
        unsigned op;
        int immediate;
        if (!aj_shared_integer(words[i], 0, UINT32_MAX)) return 0;
        uint32_t word = (uint32_t)bender_unwrap_number(words[i]);
        if (i + 1 == length ? (word & 255u) != JOP_RETURN :
            !aj_decode_math(word, &op, &immediate)) return 0;
        out->words[i] = word;
    }
    Bender gen = aj_shared_field(info, "codegen");
    if (bender_checktype(gen, BENDER_NIL)) gen = bender_wrap_integer(0);
    if (!aj_shared_integer(gen, 0, 3)) return 0;
    const uint8_t *source = bender_unwrap_string(id[0]), *name = bender_unwrap_string(id[2]);
    int32_t slen = bender_string_length(source), nlen = bender_string_length(name);
    if (!slen || (size_t)slen > sizeof out->source || !nlen || (size_t)nlen > sizeof out->name) return 0;
    memcpy(out->source, source, (size_t)slen);
    memcpy(out->name, name, (size_t)nlen);
    out->source_len = slen;
    out->name_len = nlen;
    out->line = bender_unwrap_integer(id[1]);
    out->codegen = (unsigned)bender_unwrap_integer(gen);
    out->arity = arity;
    out->length = length;
    return 1;
}

static int aj_shared_rows(Bender value) {
    const Bender *rows;
    int32_t length;
    if (!bender_indexed_view(value, &rows, &length) || length > 16384) return 0;
    /* A duplicate identity is ambiguous even if only one row was hot or
     * had bytecode. Validate the whole sequence before exposing any row. */
    BenderTable *unique = bender_table(length);
    for (int32_t i = 0; i < length; ++i) {
        const Bender *row = aj_shared_vector(rows[i], 2);
        const Bender *id = row ? aj_shared_vector(row[0], 3) : NULL;
        if (!id || !aj_shared_dictionary(row[1]) || !aj_shared_integer(id[1], -1, INT32_MAX) ||
            !(bender_checktype(id[0], BENDER_STRING) || bender_checktype(id[0], BENDER_NIL)) ||
            !(bender_checktype(id[2], BENDER_STRING) || bender_checktype(id[2], BENDER_NIL))) return 0;
        if (bender_checktype(id[0], BENDER_NIL) || bender_checktype(id[2], BENDER_NIL) ||
            bender_unwrap_integer(id[1]) < 0) continue;
        Bender key = bender_wrap_tuple(bender_tuple_n(id, 3));
        Bender previous = bender_table_rawget(unique, key);
        bender_table_put(unique, key, bender_checktype(previous, BENDER_NIL) ? row[1] : bender_wrap_false());
    }
    unsigned count = 0;
    for (int32_t i = 0; i < unique->capacity && count < AJ_SHARED_MAX; ++i) {
        const BenderKV *kv = unique->data + i;
        if (!bender_checktype(kv->key, BENDER_TUPLE) || !aj_shared_dictionary(kv->value)) continue;
        if (aj_shared_project(bender_unwrap_tuple(kv->key), kv->value, aj_shared_records + count))
            ++count;
    }
    aj_shared_count = count;
    return 1;
}

static int aj_shared_extract(BenderParser *parser, AJSharedFile raw, AJSharedFile workload) {
    BenderTryState state;
    if (bender_try(&state)) {
        bender_restore(&state);
        return 0;
    }
    Bender rec, rows;
    int ok = aj_shared_parse(parser, workload, &rec) && aj_shared_workload(rec, raw) &&
             aj_shared_parse(parser, raw, &rows) && aj_shared_rows(rows);
    bender_restore(&state);
    return ok;
}

static int aj_shared_load(const char *root, const char *dir, const char *key) {
    if (!*key || strchr(key, '/')) return AJ_SHARED_INVALID;
    char path[4096];
    int n = snprintf(path, sizeof path, "%s/%s/%s", root, dir, key);
    if (n < 0 || (size_t)n + sizeof(".workload") > sizeof path) return AJ_SHARED_INVALID;
    AJSharedFile raw = {0}, workload = {0};
    int result = aj_shared_read(path, AJ_SHARED_RAW_MAX, &raw);
    if (result == AJ_SHARED_OK) {
        memcpy(path + n, ".workload", sizeof(".workload"));
        result = AJ_SHARED_INVALID;
        if (aj_shared_read(path, AJ_SHARED_WORK_MAX, &workload) == AJ_SHARED_OK) {
            /* The C parser's intermediate values and the temporary identity
             * map belong only to this startup VM. Retain only bounded byte
             * copies after resuming collection. */
            int lock = bender_gclock();
            BenderParser parser;
            bender_parser_init(&parser);
            if (aj_shared_extract(&parser, raw, workload)) result = AJ_SHARED_OK;
            bender_parser_deinit(&parser);
            bender_gcunlock(lock);
        }
    }
    free(raw.data);
    free(workload.data);
    return result;
}

static void aj_shared_start(void) {
    const char *train = getenv("BENDER_JIT_TRAIN");
    if (getenv("BENDER_JIT_PROFILE") || (train && !strcmp(train, "1"))) {
        aj_shared_epoch = "explicit";
        return;
    }
    if (!BENDER_AOT_SRC_HASH[0] || !BENDER_AOT_PATH_TAG[0]) return;
    const char *root = getenv("XDG_CACHE_HOME"), *dir = "bender/pgo";
    if (!root || !*root) { root = getenv("HOME"); dir = ".cache/bender/pgo"; }
    if (!root || !*root) return;
    int result = aj_shared_load(root, dir, BENDER_SHARED_DEV_KEY);
    if (result == AJ_SHARED_OK) aj_shared_epoch = "current";
    const char *previous = BENDER_SHARED_DEV_PREVIOUS;
    if (result == AJ_SHARED_MISSING && *previous) {
        result = aj_shared_load(root, dir, previous);
        if (result == AJ_SHARED_OK) aj_shared_epoch = "previous";
    }
    aj_shared_rejected = result == AJ_SHARED_INVALID;
}

static int aj_shared_identity(const AJSharedRecord *r, const BenderFuncDef *d) {
    unsigned gen = ((uint32_t)d->flags & BENDER_FUNCDEF_FLAG_CODEGEN_MASK) >> BENDER_FUNCDEF_FLAG_CODEGEN_SHIFT;
    return d->sourcemap && d->sourcemap[0].line == r->line && r->codegen == gen &&
           d->name && bender_string_length(d->name) == r->name_len &&
           d->source && bender_string_length(d->source) == r->source_len &&
           !memcmp(d->name, r->name, (size_t)r->name_len) &&
           !memcmp(d->source, r->source, (size_t)r->source_len);
}

static int aj_shared_numeric(const Bender *slots, unsigned arity) {
    for (unsigned i = 0; i < arity; ++i)
        if (!bender_checktype(slots[i], BENDER_NUMBER)) return 0;
    return 1;
}

static unsigned aj_shared_match(const BenderFuncDef *d, const Bender *slots) {
    for (unsigned i = 0; i < aj_shared_count; ++i) {
        const AJSharedRecord *r = aj_shared_records + i;
        if (r->arity == d->arity && r->length == d->bytecode_length &&
            !memcmp(r->words, d->bytecode, (size_t)r->length * sizeof(*r->words)) &&
            aj_shared_identity(r, d) && aj_shared_numeric(slots, (unsigned)r->arity)) return i + 1;
    }
    return 0;
}

static void aj_shared_report(void) {
    fprintf(stderr, "shared-jit: records=%u epoch=%s rejected=%d matches=%u entries=%llu\n",
            aj_shared_count, aj_shared_epoch, aj_shared_rejected, AJ_READ(aj_shared_matches),
            (unsigned long long)AJ_READ(aj_shared_entries));
}
#endif

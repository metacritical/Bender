/* AI-authored: test the checked-in descriptors against the actual core image. */
#include <bender.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(BENDER_NATIVE_EXECUTORS) && (defined(__GNUC__) || defined(__clang__))
extern const BenderNativeCode *const *bender_linalg_native_codes(int32_t *count);

static void require(int ok, const char *why) {
    if (!ok) {
        fprintf(stderr, "linalg native identity: %s\n", why);
        exit(EXIT_FAILURE);
    }
}

static int named(BenderFunction *f, const char *name, const char *source) {
    return f->def->name && f->def->source && !bender_cstrcmp(f->def->name, name) &&
           !bender_cstrcmp(f->def->source, source);
}

static BenderFunction *follow(BenderFunction *from, const char *name) {
    BenderFunction *out = NULL;
    for (int32_t i = 0; i < from->def->constants_length; ++i) {
        Bender x = from->def->constants[i];
        if (!bender_checktype(x, BENDER_FUNCTION)) continue;
        BenderFunction *f = bender_unwrap_function(x);
        if (!named(f, name, "src/linalg/tensor.ben")) continue;
        require(!out, "ambiguous private function constant");
        out = f;
    }
    require(out != NULL, "missing private function constant");
    return out;
}

static BenderTuple actual_roots(BenderTable *env) {
    Bender zeros;
    require(bender_resolve(env, bender_csymbol("linalg/zeros"), &zeros) == BENDER_BINDING_DEF &&
            bender_checktype(zeros, BENDER_FUNCTION), "missing linalg/zeros");
    BenderFunction *f = bender_unwrap_function(zeros);
    require(named(f, "linalg/zeros", "src/linalg/tensor.ben"), "wrong linalg/zeros provenance");
    f = follow(follow(follow(f, "la-new"), "la-make"), "la-attach");
    BenderTuple roots = NULL;
    for (int32_t i = 0; i < f->def->constants_length; ++i) {
        Bender x = f->def->constants[i];
        if (!bender_checktype(x, BENDER_TABLE)) continue;
        Bender value = bender_table_get(bender_unwrap_table(x), bender_ckeywordv("roots"));
        if (!bender_checktype(value, BENDER_TUPLE)) continue;
        require(!roots, "ambiguous private root table");
        roots = bender_unwrap_tuple(value);
    }
    require(roots && bender_tuple_length(roots) > 0, "missing private root table");
    return roots;
}

/* Independent metadata comparison, before exercising runtime admission. */
static int identity(const BenderFuncDef *d, const BenderNativeCode *n) {
    if (d->bytecode_length != n->length || d->slotcount != n->slotcount ||
        d->arity != n->arity || d->min_arity != n->min_arity ||
        d->max_arity != n->max_arity || d->flags != n->flags ||
        d->constants_length != n->constants_length) return 0;
    if (memcmp(d->bytecode, n->words, (size_t)n->length * sizeof(*n->words))) return 0;
    for (int32_t i = 0; i < n->constants_length; ++i) {
        Bender live = d->constants[i];
        BenderType tag = bender_type(live);
        double number = 0;
        if (tag == BENDER_NUMBER) number = bender_unwrap_number(live);
        if (tag == BENDER_BOOLEAN) number = bender_unwrap_boolean(live) != 0;
        if ((tag != BENDER_NUMBER && tag != BENDER_BOOLEAN && tag != BENDER_NIL) ||
            (tag == BENDER_NUMBER && !isfinite(number))) tag = BENDER_NATIVE_OPAQUE;
        const BenderNativeConstant *c = n->constants + i;
        if (tag != c->type) return 0;
        if ((tag == BENDER_NUMBER || tag == BENDER_BOOLEAN) &&
            memcmp(&number, &c->number, sizeof(number))) return 0;
    }
    return 1;
}

static void reject_mutants(BenderFunction *f, const BenderNativeCode *n) {
    BenderNativeCode mutant = *n;
    const BenderNativeCode *original = f->def->native_code;
    uint32_t *words = malloc((size_t)n->length * sizeof(*words));
    require(words != NULL, "allocate mutant words");
    memcpy(words, n->words, (size_t)n->length * sizeof(*words));
    words[n->length / 2] ^= UINT32_C(0x100);
    mutant.words = words;
    require(!bender_native_register(f, &mutant) && !f->def->native_code,
            "one-word mutant was not refused");
    free(words);
    mutant = *n;
    mutant.constants_length++;
    require(!bender_native_register(f, &mutant) && !f->def->native_code,
            "constant-count mutant was not refused");
    require(original && bender_native_register(f, original), "original descriptor did not reattach");
}

static void check_dispatch(BenderTable *env, BenderTuple roots) {
    Bender result;
    uint64_t before = bender_native_stat(BENDER_NATIVE_STAT_VM_EXITS);
    require(!bender_dostring(env,
        "(assert (deep= @[6 8 10 12] (linalg/to-array (linalg/add "
        "(linalg/from-array [1 2 3 4] 4) (linalg/from-array [5 6 7 8] 4)))))",
        "linalg-identity-test.ben", &result), "public linalg/add workload failed");
    require(bender_native_stat(BENDER_NATIVE_STAT_VM_EXITS) > before,
            "public workload produced no VM-wide native exit");
    int seen = 0;
    for (int32_t i = 0; i < bender_tuple_length(roots); ++i) {
        BenderFunction *f = bender_unwrap_function(roots[i]);
        if (named(f, "la-add64!", "src/linalg/elementwise.ben")) {
            require(f->def->native_code != NULL, "public workload did not attach la-add64!");
            seen = 1;
        }
    }
    require(seen, "missing actual la-add64! root");
}

int main(void) {
    bender_init();
    BenderTable *env = bender_core_env(NULL);
    BenderTuple roots = actual_roots(env);
    int32_t count = 0, matched = 0;
    int32_t len = bender_tuple_length(roots);
    int32_t positives = 0, multi_roots = 0, aliases = 0;
    const BenderNativeCode *const *codes = bender_linalg_native_codes(&count);
    int32_t *witness = malloc((size_t)count * sizeof(*witness));
    int32_t *first = malloc((size_t)len * sizeof(*first));
    require(count > 0 && witness && first, "missing descriptors or matrix allocation failed");
    for (int32_t j = 0; j < len; ++j) {
        require(bender_checktype(roots[j], BENDER_FUNCTION), "non-function root");
        first[j] = -1;
    }
    for (int32_t i = 0; i < count; ++i) {
        witness[i] = -1;
        for (int32_t j = 0; j < len; ++j) {
            BenderFunction *f = bender_unwrap_function(roots[j]);
            int exact = identity(f->def, codes[i]);
            require(exact == !!bender_native_matches(f->def, codes[i]),
                    "independent identity disagrees with runtime validator");
            if (!exact) continue;
            ++positives;
            if (first[j] < 0) first[j] = i;
            else {
                ++multi_roots;
                fprintf(stderr, "root %s matches descriptors %d and %d\n",
                        (const char *)f->def->name, first[j], i);
            }
            if (witness[i] < 0) witness[i] = j;
        }
        matched += witness[i] >= 0;
        if (witness[i] < 0) fprintf(stderr, "descriptor %d: no exact live function\n", i);
    }
    fprintf(stderr, "linalg native identity: %d/%d descriptors, %d positive pairs ",
            matched, count, positives);
    fprintf(stderr, "across %d roots, %d extra matches for previously matched roots\n",
            len, multi_roots);
    require(matched == count, "checked-in descriptor identity mismatch");
    check_dispatch(env, roots);
    for (int32_t j = 0; j < len; ++j) {
        BenderFunction *f = bender_unwrap_function(roots[j]);
        const BenderNativeCode *expect = first[j] < 0 ? NULL : codes[first[j]];
        require(f->def->native_code == expect, "actual attach did not choose first exact match");
        aliases += expect != NULL;
    }
    for (int32_t i = 0; i < count; ++i) {
        BenderFunction *f = bender_unwrap_function(roots[witness[i]]);
        require(bender_native_register(f, codes[i]), "explicit validator rejected exact witness");
        reject_mutants(f, codes[i]);
        require(bender_native_register(f, codes[first[witness[i]]]), "restore first-match descriptor");
    }
    printf("linalg native validator: %d roots attached, all %d word/count mutant pairs refused\n",
           aliases, count);
    free(first);
    free(witness);
    bender_deinit();
    return EXIT_SUCCESS;
}
#else
int main(void) {
    puts("SKIP linalg native identity: runtime has no linked executors");
    return 77;
}
#endif

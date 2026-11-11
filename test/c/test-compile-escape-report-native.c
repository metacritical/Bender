/* AI-authored actual existing-executor/report immutation witness.
 * Compile both macro modes from one hash-verified isolated amalgamation.
 * The generated descriptor/executor comes unchanged from existing fixture and
 * existing emitter. No synthetic descriptor is used for this witness. */
#ifndef C0_AMALGAMATION
#error "source-verified amalgamation required"
#endif
#include C0_AMALGAMATION
#include <assert.h>
#include <stdio.h>
#include NATIVE_EXECUTOR_C

static void semantic_snapshot(BenderFuncDef *d, unsigned char *out) {
    memcpy(out, (char *)d + offsetof(BenderFuncDef, environments),
           sizeof(*d) - offsetof(BenderFuncDef, environments));
}
static BenderFunction *load_sum(BenderTable *env) {
    FILE *file = fopen("test/fixtures/native-executor.ben", "rb"); assert(file);
    /* Read only the existing numeric-sum definition: no imported workload or
     * source rewrite, same exact fixture bytes through first balanced form. */
    char source[4096]; size_t count = 0; int depth = 0;
    do {
        int ch = fgetc(file); assert(ch != EOF && count + 1 < sizeof(source));
        source[count++] = (char)ch;
        depth += ch == '('; depth -= ch == ')';
    } while (depth || count == 0);
    source[count] = 0; fclose(file);
    assert(!bender_dostring(env, source, "test/fixtures/native-executor.ben", NULL));
    Bender x;
    assert(bender_resolve(env, bender_csymbol("numeric-sum"), &x));
    assert(bender_checktype(x, BENDER_FUNCTION));
    return bender_unwrap_function(x);
}
static void inspect_unchanged(BenderFunction *f) {
    BenderFuncDef *d = f->def;
    unsigned char before[sizeof(*d)], after[sizeof(*d)]; semantic_snapshot(d, before);
    uint32_t *words = malloc((size_t)d->bytecode_length * sizeof(uint32_t)); assert(words);
    memcpy(words, d->bytecode, (size_t)d->bytecode_length * sizeof(uint32_t));
    Bender *constants = malloc((size_t)(d->constants_length + 1) * sizeof(Bender)); assert(constants);
    memcpy(constants, d->constants, (size_t)d->constants_length * sizeof(Bender));
    uint64_t epoch = bender_vm.native_epoch;
    uint32_t generation = bender_native_registry_generation();
    uint64_t entries = C0_NATIVE_ENTRIES, ops = C0_NATIVE_OPS;
    size_t roots = bender_vm.root_count, shadows = bender_vm.shadow_count;
    Bender r = bender_bytecode_inventory(f, 1);
    semantic_snapshot(d, after);
    assert(!memcmp(before, after, sizeof(*d) - offsetof(BenderFuncDef, environments)));
    assert(!memcmp(words, d->bytecode, (size_t)d->bytecode_length * sizeof(uint32_t)));
    assert(!memcmp(constants, d->constants, (size_t)d->constants_length * sizeof(Bender)));
    assert(epoch == bender_vm.native_epoch && generation == bender_native_registry_generation());
    assert(entries == C0_NATIVE_ENTRIES && ops == C0_NATIVE_OPS);
    assert(roots == bender_vm.root_count && shadows == bender_vm.shadow_count);
    Bender status = bender_table_rawget(bender_unwrap_table(r), bender_ckeywordv("status"));
    assert(bender_checktype(status, BENDER_KEYWORD) && !bender_cstrcmp(bender_unwrap_keyword(status), "ok"));
    free(words); free(constants);
}
static void execute(BenderFunction *f) {
    Bender arg = bender_wrap_integer(100), out;
    BenderFiber *fiber = NULL;
    BenderSignal signal = bender_pcall(f, 1, &arg, &out, &fiber);
    /* Any quantum interruption must complete before the result/counter verdict. */
    while (signal == BENDER_SIGNAL_INTERRUPT) signal = bender_continue(fiber, bender_wrap_nil(), &out);
    assert(signal == BENDER_SIGNAL_OK && bender_unwrap_number(out) == 4950);
}
int main(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL); bender_gcroot(bender_wrap_table(env));
    BenderFunction *f = load_sum(env);
    assert(bender_native_matches(f->def, &C0_NATIVE_CODE));
#ifdef BENDER_NATIVE_EXECUTORS
    assert(bender_native_register(f, &C0_NATIVE_CODE));
    assert(f->def->native_code == &C0_NATIVE_CODE);
#else
    assert(!bender_native_register(f, &C0_NATIVE_CODE));
    assert(!f->def->native_code);
#endif
    execute(f);
    uint64_t entries_before = C0_NATIVE_ENTRIES, ops_before = C0_NATIVE_OPS;
#ifdef BENDER_NATIVE_EXECUTORS
    assert(entries_before > 0 && ops_before > 0);
#else
    assert(entries_before == 0 && ops_before == 0);
#endif
    inspect_unchanged(f); inspect_unchanged(f);
    execute(f);
#ifdef BENDER_NATIVE_EXECUTORS
    assert(C0_NATIVE_ENTRIES > entries_before && C0_NATIVE_OPS > ops_before);
    printf("C0 native-on attached=1 before-entries=%llu before-useful-ops=%llu after-entries=%llu after-useful-ops=%llu result=4950 report-only-snapshot=unchanged\n",
        (unsigned long long)entries_before, (unsigned long long)ops_before,
        (unsigned long long)C0_NATIVE_ENTRIES, (unsigned long long)C0_NATIVE_OPS);
#else
    assert(C0_NATIVE_ENTRIES == 0 && C0_NATIVE_OPS == 0);
    puts("C0 native-off attached=0 entries=0 useful-ops=0 result=4950 report-only-snapshot=unchanged");
#endif
    bender_deinit(); return 0;
}

/* AI-authored ordinary capture geometry witness, NOT an optimization.
 * Baseline actual env lengths, source-derived MODELED detach payload only. */
#ifndef C1_BASELINE_AMALGAMATION
#error "Use exact source-bound full amalgamation"
#endif
#include C1_BASELINE_AMALGAMATION
#ifdef NDEBUG
#error "Capture baseline requires active assertions"
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int checks, instances;
#define CHECK(x) do { assert(x); checks++; } while (0)
static BenderTable *env;
static BenderFunction *factory(int wide) {
    char source[1024];
    size_t at = (size_t)snprintf(source, sizeof(source), "(fn [a");
    for (int i = 0; i < (wide ? 31 : 0); i++) {
        int n = snprintf(source + at, sizeof(source) - at, " u%d", i);
        CHECK(n > 0 && (size_t)n < sizeof(source) - at); at += (size_t)n;
    }
    int n = snprintf(source + at, sizeof(source) - at, "] (fn [] a))");
    CHECK(n > 0 && (size_t)n < sizeof(source) - at);
    Bender out;
    CHECK(!bender_dostring(env, source, "C1-capture-baseline", &out));
    CHECK(bender_checktype(out, BENDER_FUNCTION));
    bender_gcroot(out); /* before further VM calls, allocation, formatting or GC */
    return bender_unwrap_function(out);
}
static BenderCaptureResult stable(BenderFunction *f) {
    BenderCaptureResult r;
    size_t shadows = bender_vm.shadow_count, roots = bender_vm.root_count;
    uint64_t epoch = bender_vm.native_epoch, code_epoch = bender_vm.native_code_epoch;
    uint32_t generation = bender_native_registry_generation();
    /* Snapshot interval is ONLY this diagnostic, never includes VM execution. */
    unsigned char before[sizeof(BenderFuncDef)] = {0}, after[sizeof(BenderFuncDef)] = {0};
    memcpy(before, (char *)f->def + offsetof(BenderFuncDef, environments),
           sizeof(BenderFuncDef) - offsetof(BenderFuncDef, environments));
    bender_capture_analyze(f, NULL, &r);
    memcpy(after, (char *)f->def + offsetof(BenderFuncDef, environments),
           sizeof(BenderFuncDef) - offsetof(BenderFuncDef, environments));
    CHECK(!memcmp(before, after, sizeof(BenderFuncDef) - offsetof(BenderFuncDef, environments)));
    CHECK(shadows == bender_vm.shadow_count && roots == bender_vm.root_count);
    CHECK(epoch == bender_vm.native_epoch && code_epoch == bender_vm.native_code_epoch);
    CHECK(generation == bender_native_registry_generation());
    CHECK(r.status == C1_STABLE_BINDING && !r.lowering_authority && r.may_return);
    CHECK(r.cell_count == 1 && r.cells[0].slot == 0 && r.cells[0].entry_parameter);
    CHECK(r.cells[0].value_kind == C1_VALUE_UNKNOWN && !r.cells[0].deep_scalar);
    CHECK(r.use_count > 0 && f->def->defs_length == 1);
    for (int i = 0; i < r.use_count; i++) CHECK(r.uses[i].environment == 0 && r.uses[i].slot == 0);
    CHECK(f->def->defs[0]->environments_length == 1 && f->def->defs[0]->environments[0] == -1);
    return r;
}
static BenderFunction *invoke(BenderFunction *f, int argc, Bender *args) {
    Bender out = bender_wrap_nil();
    BenderSignal signal = bender_pcall(f, argc, args, &out, NULL);
    /* Unexpected INTERRUPT is a failure, not resumed/hidden by this witness. */
    CHECK(signal == BENDER_SIGNAL_OK);
    CHECK(bender_checktype(out, BENDER_FUNCTION));
    bender_gcroot(out); /* immediately; no VM operation/format/GC before this */
    return bender_unwrap_function(out);
}
static void result42(BenderFunction *f) {
    Bender out;
    CHECK(bender_pcall(f, 0, NULL, &out, NULL) == BENDER_SIGNAL_OK);
    CHECK(bender_checktype(out, BENDER_NUMBER) && bender_unwrap_number(out) == 42);
}
static void geometry(BenderFunction *p, BenderFunction *f, int expected_length) {
    CHECK(f->def == p->def->defs[0] && f->def->environments_length == 1);
    BenderFuncEnv *e = f->envs[0];
    CHECK(e && bender_env_valid(e));
    CHECK(e->offset == 0 && e->length == p->def->slotcount && e->length == expected_length);
    CHECK(e->length > 0 && e->as.values);
    CHECK(bender_checktype(e->as.values[0], BENDER_NUMBER) && bender_unwrap_number(e->as.values[0]) == 42);
}
static void run_factory(int wide) {
    const char *name = wide ? "wide" : "narrow";
    BenderFunction *p = factory(wide);
    int argc = wide ? 32 : 1;
    CHECK(p->def->arity == argc && p->def->slotcount >= argc && p->def->slotcount <= 256);
    BenderCaptureResult proof = stable(p);
    Bender args[32];
    for (int i = 0; i < argc; i++) args[i] = bender_wrap_integer(i ? 100 + i : 42);
    BenderFunction *closures[32];
    for (int i = 0; i < 32; i++) {
        closures[i] = invoke(p, argc, args);
        geometry(p, closures[i], p->def->slotcount);
        result42(closures[i]);
        BenderFuncEnv *e = closures[i]->envs[0];
        int retained = p->def->closure_bitset ? !!(p->def->closure_bitset[0] & 1u) : 1;
        CHECK(retained);
        printf("capture-baseline factory=%s instance=%d parent_arity=%d parent_slotcount=%d "
               "used_capture_cells=%d closure_env_count=%d detached_env_length=%d offset=%d "
               "captured_slot=0 retainedbit=%d sizeof_Bender=%zu modeled_detach_payload_bytes=%zu "
               "modeled_onecell_payload_bytes=%zu result=42\n", name, i, argc, p->def->slotcount,
               proof.cell_count, closures[i]->def->environments_length, e->length, e->offset,
               retained, sizeof(Bender), sizeof(Bender) * (size_t)e->length, sizeof(Bender));
        instances++;
    }
    bender_collect();
    for (int i = 0; i < 32; i++) { geometry(p, closures[i], p->def->slotcount); result42(closures[i]); }
    stable(p); /* fresh analysis-only snapshot after legitimate VM/GC state changes */
    printf("capture-baseline-summary factory=%s executed_instances=32 used_capture_cells=1 "
           "actual_parent_slotcount=%d modeled_detach_payload_bytes_per_instance=%zu "
           "modeled_onecell_payload_bytes_per_instance=%zu allocator_telemetry=0 optimized=0\n",
           name, p->def->slotcount, sizeof(Bender) * (size_t)p->def->slotcount, sizeof(Bender));
}
int main(void) {
    CHECK(!bender_init());
    env = bender_core_env(NULL); bender_gcroot(bender_wrap_table(env));
    run_factory(1); run_factory(0);
    CHECK(instances == 64);
    printf("capture-baseline-complete executed_instances=%d checks=%d "
           "modeled_payload_only=1 allocator_telemetry=0 allocation_savings_claim=0\n", instances, checks);
    bender_deinit();
    return 0;
}

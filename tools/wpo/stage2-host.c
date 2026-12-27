/* AI-authored attachment of the linked Stage 2 optimizer kernel. */
#include "stage2-host.h"
#include "unit-runtime.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

BenderUnits *bender_optimizer_new(BenderTable *env);
const BenderNativeCode *bender_optimizer_code(void);
uint64_t bender_optimizer_entries(void);
uint64_t bender_optimizer_ops(void);
BenderBuildConfig bender_optimizer_config(void);

static BENDER_THREAD_LOCAL struct {
    uint64_t vm;
    const BenderNativeCode *code;
    uint64_t live;
    uint64_t initial_entries;
    uint64_t initial_ops;
    int trace;
} stage2;

static int flag_enabled(const char *name) {
    const char *value = getenv(name);
    return value && strcmp(value, "1") == 0;
}

static int compatible_config(void) {
    const BenderBuildConfig host = bender_config_current();
    const BenderBuildConfig native = bender_optimizer_config();
    return native.major == host.major && native.minor == host.minor &&
           native.patch == host.patch && native.bits == host.bits;
}

static int kernel_shape(const BenderFuncDef *def) {
    return def->arity == 3 && def->min_arity == 3 && def->max_arity == 3 &&
           !def->environments_length &&
           !(def->flags & (BENDER_FUNCDEF_FLAG_VARARG | BENDER_FUNCDEF_FLAG_NEEDSENV |
                           BENDER_FUNCDEF_FLAG_STRUCTARG | BENDER_FUNCDEF_FLAG_NAMEDARGS));
}

static Bender attach(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 1);
    BenderFunction *fn = bender_getfunction(argv, 0);
    const BenderNativeCode *code = stage2.code;
    if (!code || stage2.vm != bender_vm_identity() || !kernel_shape(fn->def) ||
            (fn->def->native_code && fn->def->native_code != code) ||
            !bender_native_matches(fn->def, code))
        return bender_wrap_boolean(0);

    if (!fn->def->native_code) {
        if (!bender_native_register(fn, code)) return bender_wrap_boolean(0);
        stage2.live++;
    }
    return bender_wrap_boolean(1);
}

void bender_stage2_start(BenderTable *env) {
    uint64_t vm = bender_vm_identity();
    if (!env || !vm || stage2.vm == vm) return;
    stage2.vm = vm;
    stage2.code = NULL;
    stage2.live = 0;
    stage2.trace = flag_enabled("BENDER_STAGE2_TRACE");

    size_t mark = bender_gcshadow_mark();
    bender_gcshadow_push(bender_wrap_table(env));
    BenderUnits *units = bender_optimizer_new(env);
    Bender out;
    if (units && !bender_units_call(units, 0, 0, 0, NULL, &out) &&
            bender_checktype(out, BENDER_FUNCTION)) {
        bender_gcshadow_push(out);
        BenderFunction *fn = bender_unwrap_function(out);
        if (kernel_shape(fn->def)) {
            /* The linked bytecode remains callable when native admission fails. */
            bender_def(env, "wpo/stage2-kernel", out, NULL);
            if (!flag_enabled("BENDER_STAGE2_DISABLE") && compatible_config()) {
                const BenderNativeCode *code = bender_optimizer_code();
                if (code && !code->known_capture_mask &&
                        !(code->frame_contract & BENDER_NATIVE_CAPTURED_NUMERIC) &&
                        !fn->def->native_code && bender_native_matches(fn->def, code) &&
                        bender_native_register(fn, code)) {
                    stage2.code = code;
                    if (stage2.trace) {
                        stage2.initial_entries = bender_optimizer_entries();
                        stage2.initial_ops = bender_optimizer_ops();
                    }
                }
            }
        }
    }
    bender_units_free(units);
    bender_def(env, "wpo/stage2-attach", bender_wrap_cfunction(attach), NULL);
    bender_gcshadow_pop_to(mark);
}

void bender_stage2_stop(void) {
    if (!stage2.vm || stage2.vm != bender_vm_identity()) return;
    if (stage2.trace) {
        const int restored = stage2.code != NULL;
        uint64_t entries = restored ? bender_optimizer_entries() - stage2.initial_entries : 0;
        uint64_t ops = restored ? bender_optimizer_ops() - stage2.initial_ops : 0;
        fprintf(stderr, "wpo/stage2 restored=%d live=%" PRIu64 " entries=%" PRIu64 " ops=%" PRIu64 "\n",
                restored, stage2.live, entries, ops);
    }
    stage2.code = NULL;
    stage2.vm = 0;
}

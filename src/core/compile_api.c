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

/* AI-authored module split: compiler lifecycle and entry points:
 * optimization level and legacy-codegen switches, benderc_init/deinit,
 * benderc_optimize_funcdef with analysis retention, benderc_pin,
 * bender_compile_lint, bender_compile and the compile core library (compile,
 * compile/escape-report). Moved verbatim from src/core/compile.c (behavior-
 * preserving refactor); see docs/internals/compiler-module-map.md. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "compile.h"
#include "compile_internal.h"
#include "emit.h"
#include "vector.h"
#include "util.h"
#include "state.h"
#include "regalloc.h"
#include "superops.h"
#endif

static int32_t to_optimization_level(Bender x) {
    if (!bender_checkint(x)) return 1;
    int32_t int_level = bender_unwrap_integer(x);
    return int_level;
}

/* AI-authored (bytecode increment 1) kill switch. Either the process-wide
 * environment variable BENDER_CODEGEN_LEGACY (any value except empty or
 * "0") or a truthy :legacy-codegen key in the compile environment (also a
 * dynamic binding, since the fiber env is the default compile env)
 * restores the pre-increment code generator byte-for-byte. */
static int benderc_legacy_codegen_requested(BenderTable *env) {
    if (bender_truthy(bender_table_get_keyword(env, "legacy-codegen"))) return 1;
    const char *v = getenv("BENDER_CODEGEN_LEGACY");
    return v && v[0] && !(v[0] == '0' && v[1] == '\0');
}

/* AI-authored WPO evidence. Only the environment's own array opts in; a
 * malformed or inherited setting is ignored. Capture the sink at entry so
 * changes to the environment during a macro do not redirect this compile. */
struct BenderWpoBinding {
    const uint8_t *name;
    BenderSourceMapping mapping;
    uint32_t scope;
    int32_t function;
    int32_t pc;
    int32_t declaration;
    int32_t slot;
    BenderWpoBindingKind kind;
    int mutable;
};

struct BenderWpoFunction {
    int32_t parent;
    int32_t child_index;
    int32_t depth;
    int32_t bytecode_start;
    BenderTuple path; /* Built and pinned during publication. */
};

BENDERC_PRIVATE void benderc_wpo_enter_scope(BenderCompiler *c) {
    BenderScope *scope = c->scope;
    scope->wpo_scope_id = c->wpo_next_scope_id++;
    scope->wpo_record_start = bender_v_count(c->wpo_records);
    if (!(scope->flags & BENDER_SCOPE_FUNCTION)) {
        scope->wpo_function = scope->parent->wpo_function;
        return;
    }

    BenderWpoFunction fn = {-1, -1, 0, scope->bytecode_start, NULL};
    if (scope->parent) {
        BenderScope *owner = scope->parent;
        while (!(owner->flags & BENDER_SCOPE_FUNCTION)) owner = owner->parent;
        fn.parent = owner->wpo_function;
        fn.child_index = bender_v_count(owner->defs);
        fn.depth = c->wpo_functions[fn.parent].depth + 1;
    }
    scope->wpo_function = bender_v_count(c->wpo_functions);
    bender_v_push(c->wpo_functions, fn);
}

BENDERC_PRIVATE void benderc_wpo_discard_scope(BenderCompiler *c) {
    /* This covers both throwaway code and the first lowering of a while
     * that has to be compiled again as a function by the ordinary compiler. */
    if (c->wpo_records) bender_v__cnt(c->wpo_records) = c->scope->wpo_record_start;
}

BENDERC_PRIVATE void benderc_wpo_record(BenderCompiler *c, SymPair *pair, BenderWpoBindingKind kind) {
    if (kind == BENDERC_WPO_BIND) {
        /* Only lexical bindings with frame storage have a meaningful slot. */
        if (pair->slot.index < 0 || pair->slot.envindex >= 0 ||
                (pair->slot.flags & (BENDER_SLOT_REF | BENDER_SLOT_CONSTANT))) return;
        pair->wpo_binding = bender_v_count(c->wpo_records);
        benderc_pin(c, bender_wrap_symbol(pair->sym));
    } else if (pair->wpo_binding < 0) {
        return;
    }
    int32_t function = c->scope->wpo_function;
    BenderWpoBinding record = {
        pair->sym, c->current_mapping, c->scope->wpo_scope_id, function,
        bender_v_count(c->buffer) - c->wpo_functions[function].bytecode_start,
        pair->wpo_binding, pair->slot.index, kind, !!(pair->slot.flags & BENDER_SLOT_MUTABLE)
    };
    bender_v_push(c->wpo_records, record);
}

static BenderTuple benderc_wpo_path(BenderCompiler *c, int32_t index) {
    BenderWpoFunction *fn = c->wpo_functions + index;
    if (fn->path) return fn->path;
    Bender *path = bender_tuple_begin(fn->depth);
    for (int32_t i = fn->depth; i > 0; i--) {
        BenderWpoFunction *part = c->wpo_functions + index;
        path[i - 1] = bender_wrap_integer(part->child_index);
        index = part->parent;
    }
    fn->path = bender_tuple_end(path);
    benderc_pin(c, bender_wrap_tuple(fn->path));
    return fn->path;
}

/* Publish one contiguous batch only after a successful compile. :id is the
 * destination index of the :bind record, shared by every resolution of that
 * binding. :slot is always the binding owner's frame slot. :mutable describes
 * the compiler's slot flag; :write describes a resolved set or declare fill.
 *
 * :function-path, :scope and :emission-pc describe the site of the recorded
 * event. The path uses child indices at emission and PC is the buffer cursor
 * relative to that function, not necessarily an instruction for this event.
 * Optimizers can delete, move or inline code and renumber child indices, so
 * consumers must verify possible matches against finalized code. :line and
 * :column are the compiler's form mapping (-1 if unknown), not token spans.
 * :source is present only when provided to compile. */
static void benderc_wpo_publish(BenderCompiler *c) {
    BenderArray *sink = c->wpo_bindings;
    int32_t count = bender_v_count(c->wpo_records);
    if (!sink || !count || count > INT32_MAX - sink->count) return;
    int32_t start = sink->count;
    int32_t total = start + count;
    if ((uint64_t)total > SIZE_MAX / sizeof(Bender)) return;
    bender_array_ensure(sink, total, (uint64_t)total * 2 > SIZE_MAX / sizeof(Bender) ? 1 : 2);

    static const char *const key_names[] = {
        "id", "batch", "kind", "name", "slot", "mutable", "scope",
        "function-path", "emission-pc", "line", "column", "source"
    };
    static const char *const kind_names[] = {"bind", "read", "write"};
    Bender keys[sizeof(key_names) / sizeof(*key_names)];
    Bender kinds[sizeof(kind_names) / sizeof(*kind_names)];
    for (size_t i = 0; i < sizeof(keys) / sizeof(*keys); i++) {
        keys[i] = bender_ckeywordv(key_names[i]);
        benderc_pin(c, keys[i]);
    }
    for (size_t i = 0; i < sizeof(kinds) / sizeof(*kinds); i++) {
        kinds[i] = bender_ckeywordv(kind_names[i]);
        benderc_pin(c, kinds[i]);
    }
    for (int32_t i = 0; i < count; i++) {
        const BenderWpoBinding *site = c->wpo_records + i;
        BenderTuple path = benderc_wpo_path(c, site->function);
        Bender values[] = {
            bender_wrap_integer(start + site->declaration),
            bender_wrap_integer(start),
            kinds[site->kind],
            bender_wrap_symbol(site->name),
            bender_wrap_integer(site->slot),
            site->mutable ? bender_wrap_true() : bender_wrap_false(),
            bender_wrap_number(site->scope),
            bender_wrap_tuple(path),
            bender_wrap_integer(site->pc),
            bender_wrap_integer(site->mapping.line),
            bender_wrap_integer(site->mapping.column),
            c->source ? bender_wrap_string(c->source) : bender_wrap_nil()
        };
        int32_t field_count = (int32_t)(sizeof(values) / sizeof(*values)) - !c->source;
        BenderKV *record = bender_struct_begin(field_count);
        for (int32_t j = 0; j < field_count; j++)
            bender_struct_put(record, keys[j], values[j]);
        /* Capacity is already reserved; no allocation to grow the sink. */
        bender_array_push(sink, bender_wrap_struct(bender_struct_end(record)));
    }
}

/* Initialize a compiler */
static void benderc_init(BenderCompiler *c, BenderTable *env, const uint8_t *where, BenderArray *lints) {
    c->scope = NULL;
    c->buffer = NULL;
    c->mapbuffer = NULL;
    c->recursion_guard = BENDER_RECURSION_GUARD;
    c->env = env;
    c->source = where;
    c->current_mapping.line = -1;
    c->current_mapping.column = -1;
    c->lints = lints;
    c->is_redef = bender_truthy(bender_table_get_keyword(c->env, "redef"));
    c->optimize = to_optimization_level(bender_table_get_keyword(c->env, "optimize"));
    c->legacy_codegen = benderc_legacy_codegen_requested(c->env);
    c->superop_codegen = benderc_superop_codegen_requested(c->env, c->legacy_codegen);
    c->ctlcond_codegen = benderc_ctlcond_codegen_requested(c->env, c->superop_codegen);
    c->def_coalesce_index = -1;
    Bender retain = bender_table_get_keyword(c->env, "retain-hinted-exports-for-analysis");
    c->retain_hinted_exports_for_analysis =
        bender_checktype(retain, BENDER_BOOLEAN) && bender_truthy(retain);
    c->retained_defs = NULL;
    c->numeric_hints = NULL;
    c->wpo_bindings = NULL;
    c->wpo_records = NULL;
    c->wpo_functions = NULL;
    c->wpo_next_scope_id = 0;
    /* Rooted pin array for compiler-held values (see benderc_pin). The
     * gcroot itself never triggers a collection, so creating and pinning
     * the empty array is atomic. */
    c->pins = bender_array(0);
    bender_gcroot(bender_wrap_array(c->pins));
    /* Publish on the VM compiler stack for GC marking. */
    c->compiler_next = bender_vm.compiler_stack;
    bender_vm.compiler_stack = c;
    /* Init result */
    c->result.error = NULL;
    c->result.status = BENDER_COMPILE_OK;
    c->result.funcdef = NULL;
    c->result.macrofiber = NULL;
    c->result.error_mapping.line = -1;
    c->result.error_mapping.column = -1;
    benderc_ssa_init(c);
    static const uint8_t option[] = "wpo-bindings";
    const BenderKV *sink = env ?
        bender_dict_find_keyword(env->data, env->capacity, option, sizeof(option) - 1) : NULL;
    if (sink && bender_checktype(sink->key, BENDER_KEYWORD) && bender_checktype(sink->value, BENDER_ARRAY)) {
        c->wpo_bindings = bender_unwrap_array(sink->value);
        bender_gcroot(sink->value);
        if (where) bender_gcroot(bender_wrap_string(where));
    }
}

/* Deinitialize a compiler struct */
static void benderc_deinit(BenderCompiler *c) {
    if (c->ssa_sink) benderc_ssa_deinit(c);
    bender_v_free(c->buffer);
    bender_v_free(c->mapbuffer);
    bender_v_free(c->retained_defs);
    bender_v_free(c->numeric_hints);
    bender_v_free(c->wpo_records);
    bender_v_free(c->wpo_functions);
    if (c->wpo_bindings) {
        if (c->source) bender_gcunroot(bender_wrap_string(c->source));
        bender_gcunroot(bender_wrap_array(c->wpo_bindings));
    }
    bender_gcunroot(bender_wrap_array(c->pins));
    bender_vm.compiler_stack = c->compiler_next;
    c->env = NULL;
}

void benderc_optimize_funcdef(BenderCompiler *c, BenderFuncDef *def) {
    if (c->retain_hinted_exports_for_analysis)
        bender_bytecode_optimize_for_analysis(def, c->optimize,
                                              c->retained_defs, bender_v_count(c->retained_defs));
    else
        bender_bytecode_optimize(def, c->optimize);
}

/* Publish only children demonstrably present in the final optimized tree.
 * This analysis-only sidecar identifies their exact disasm paths, never
 * their names; it is not part of a FuncDef or a marshaled image. */
static void benderc_record_retained_paths(BenderCompiler *c, BenderFuncDef *def,
                                         const uint8_t *path, BenderTable *paths,
                                         BenderTable *profile_paths) {
    for (int32_t j = 0; j < def->defs_length; j++) {
        BenderFuncDef *child = def->defs[j];
        BenderString childpath = bender_formatc("%s/%d", path, j);
        benderc_pin(c, bender_wrap_string(childpath));
        for (int32_t i = 0; i < bender_v_count(c->retained_defs); i++) {
            BenderRetainedDef *r = c->retained_defs + i;
            if (r->parent == def && r->child == child) {
                if (bender_truthy(r->hint))
                    bender_table_put(paths, bender_wrap_string(childpath), r->hint);
                if (r->profiled)
                    bender_table_put(profile_paths, bender_wrap_string(childpath), bender_wrap_true());
                break;
            }
        }
        benderc_record_retained_paths(c, child, childpath, paths, profile_paths);
    }
}

/* Pin a value for the duration of the compilation. The push itself can
 * trigger a collection (array growth), so root the value first (atomic),
 * then push, then drop the temporary root -- the pins array keeps it. */
void benderc_pin(BenderCompiler *c, Bender x) {
    bender_gcroot(x);
    bender_array_push(c->pins, x);
    bender_gcunroot(x);
}

/* Compile a form. */
BenderCompileResult bender_compile_lint(Bender source,
                                      BenderTable *env, const uint8_t *where, BenderArray *lints) {
    BenderCompiler c;
    BenderScope rootscope;
    BenderFopts fopts;

    benderc_init(&c, env, where, lints);

    /* Push a function scope */
    benderc_scope(&rootscope, &c, BENDER_SCOPE_FUNCTION | BENDER_SCOPE_TOP, "root");

    /* Set initial form options */
    fopts.compiler = &c;
    fopts.flags = BENDER_FOPTS_TAIL | BENDER_SLOTTYPE_ANY;
    fopts.hint = benderc_cslot(bender_wrap_nil());

    /* Compile the value */
    BenderSlot value = benderc_value(fopts, source);

    if (c.result.status == BENDER_COMPILE_OK) {
        if (c.ssa_sink) benderc_ssa_return(&c, value.ssa_value);
        BenderFuncDef *def = benderc_pop_funcdef(&c, bender_cstring("thunk"));
        bender_def_addflags(def);
        benderc_optimize_funcdef(&c, def);
        c.result.funcdef = def;
        benderc_numeric_finalize(&c, def);
        if (c.retain_hinted_exports_for_analysis) {
            BenderTable *paths = bender_table(4);
            benderc_pin(&c, bender_wrap_table(paths));
            BenderTable *profile_paths = bender_table(4);
            benderc_pin(&c, bender_wrap_table(profile_paths));
            benderc_record_retained_paths(&c, def, (const uint8_t *) "", paths, profile_paths);
            bender_table_put(env, bender_ckeywordv("analysis-retained-hint-paths"),
                            bender_wrap_table(paths));
            bender_table_put(env, bender_ckeywordv("analysis-retained-profile-paths"),
                             bender_wrap_table(profile_paths));
        }
        benderc_wpo_publish(&c);
        if (c.ssa_sink) benderc_ssa_publish(&c);
    } else {
        c.result.error_mapping = c.current_mapping;
        benderc_popscope(&c);
    }

    benderc_deinit(&c);

    return c.result;
}

BenderCompileResult bender_compile(Bender source, BenderTable *env, const uint8_t *where) {
    return bender_compile_lint(source, env, where, NULL);
}

/* C Function for compiling */
BENDER_CORE_FN(cfun_compile, "(compile ast &opt env source lints)",
              "Compiles an abstract syntax tree `ast` into a function. "
              "Returns a new function and does not modify `ast`. If "
              "compilation fails, returns an error struct with keys "
              "`:line`, `:column`, and `:error`. If a table `env` is "
              "given, specifies the environment of the fiber used during "
              "compilation. Optional argument `source` is a string or "
              "keyword that is a source path for better errors. If a "
              "`lints` array is given, linting messages will be appended to "
              "the array. Each message will be a tuple of the form `[level "
              "line col message]`.") {
    bender_sandbox_assert(BENDER_SANDBOX_COMPILE);
    bender_arity(argc, 1, 4);
    /* TEMPORARY 2b-iii: trace compiles under stress. */
    if (getenv("BENDER_COMPILE_TRACE")) {
        BenderTable *e = (argc > 1 && !bender_checktype(argv[1], BENDER_NIL))
                        ? bender_gettable(argv, 1) : bender_vm.fiber->env;
        const char *head = "?";
        if (bender_checktype(argv[0], BENDER_TUPLE)) {
            BenderTuple t = bender_unwrap_tuple(argv[0]);
            if (bender_tuple_length(t) > 0 && bender_checktype(t[0], BENDER_SYMBOL)) {
                head = (const char *) bender_unwrap_symbol(t[0]);
            } else {
                head = "(non-symbol-head)";
            }
        } else if (bender_checktype(argv[0], BENDER_SYMBOL)) {
            head = (const char *) bender_unwrap_symbol(argv[0]);
        }
        fprintf(stderr, "[compile env=%p head=%s]\n", (void *) e, head);
    }
    BenderTable *env = (argc > 1 && !bender_checktype(argv[1], BENDER_NIL))
                      ? bender_gettable(argv, 1) : bender_vm.fiber->env;
    if (NULL == env) {
        env = bender_table(0);
        bender_vm.fiber->env = env;
    }
    const uint8_t *source = NULL;
    if (argc >= 3) {
        Bender x = argv[2];
        if (bender_checktype(x, BENDER_STRING)) {
            source = bender_unwrap_string(x);
        } else if (bender_checktype(x, BENDER_KEYWORD)) {
            source = bender_unwrap_keyword(x);
        } else if (!bender_checktype(x, BENDER_NIL)) {
            bender_panic_type(x, 2, BENDER_TFLAG_STRING | BENDER_TFLAG_KEYWORD);
        }
    }
    BenderArray *lints = (argc >= 4 && !bender_checktype(argv[3], BENDER_NIL))
                        ? bender_getarray(argv, 3) : NULL;
    BenderCompileResult res = bender_compile_lint(argv[0], env, source, lints);
    if (res.status == BENDER_COMPILE_OK) {
        return bender_wrap_function(bender_thunk(res.funcdef));
    } else {
        BenderTable *t = bender_table(4);
        bender_table_put(t, bender_ckeywordv("error"), bender_wrap_string(res.error));
        if (res.error_mapping.line > 0) {
            bender_table_put(t, bender_ckeywordv("line"), bender_wrap_integer(res.error_mapping.line));
        }
        if (res.error_mapping.column > 0) {
            bender_table_put(t, bender_ckeywordv("column"), bender_wrap_integer(res.error_mapping.column));
        }
        if (res.macrofiber) {
            bender_table_put(t, bender_ckeywordv("fiber"), bender_wrap_fiber(res.macrofiber));
        }
        return bender_wrap_table(t);
    }
}

/* AI-authored explicit diagnostic; fixed errors never format input values. */
BENDER_CORE_FN(cfun_compile_escape_report,
              "(compile/escape-report function &opt options)",
              "Returns a bounded constructor/capture-shape inventory of finalized bytecode. "
              "Does not perform escape analysis or grant reuse/native permission. "
              "Omitted or nil options default to {:recurse true}; otherwise a plain struct/table "
              "may contain only :recurse with an exact Boolean. "
              "Exhaustion returns an explicit partial report with observed counts. "
              "Requires the same sandbox permission as disasm.") {
    bender_sandbox_assert(BENDER_SANDBOX_ASM);
    bender_arity(argc, 1, 2);
    if (!bender_checktype(argv[0], BENDER_FUNCTION))
        bender_panic("compile/escape-report expects a bytecode function");
    int recurse = 1;
    if (argc == 2 && !bender_checktype(argv[1], BENDER_NIL)) {
        const BenderKV *data;
        int32_t capacity, count;
        if (bender_checktype(argv[1], BENDER_TABLE)) {
            BenderTable *t = bender_unwrap_table(argv[1]);
            if (t->proto) bender_panic("compile/escape-report options must be plain");
            data = t->data; capacity = t->capacity; count = t->count;
        } else if (bender_checktype(argv[1], BENDER_STRUCT)) {
            BenderStruct t = bender_unwrap_struct(argv[1]);
            if (bender_struct_head(t)->proto) bender_panic("compile/escape-report options must be plain");
            data = t; capacity = bender_struct_capacity(t); count = bender_struct_length(t);
        } else {
            bender_panic("compile/escape-report options must be nil or a plain struct/table");
        }
        if (capacity < 0 || capacity > 64 || count < 0 || count > 1 || count > capacity)
            bender_panic("compile/escape-report options exceed bounded shape");
        for (int32_t i = 0; i < capacity; i++) {
            Bender key = data[i].key;
            if (bender_checktype(key, BENDER_NIL)) continue;
            if (!bender_checktype(key, BENDER_KEYWORD) ||
                    bender_string_length(bender_unwrap_keyword(key)) != 7 ||
                    memcmp(bender_unwrap_keyword(key), "recurse", 7))
                bender_panic("compile/escape-report unknown option");
            if (!bender_checktype(data[i].value, BENDER_BOOLEAN))
                bender_panic("compile/escape-report recurse must be Boolean");
            recurse = bender_unwrap_boolean(data[i].value);
        }
    }
    return bender_bytecode_inventory(bender_unwrap_function(argv[0]), recurse);
}

void bender_lib_compile(BenderTable *env) {
    BenderRegExt cfuns[] = {
        BENDER_CORE_REG("compile", cfun_compile),
        BENDER_CORE_REG("compile/escape-report", cfun_compile_escape_report),
        BENDER_REG_END
    };
    bender_core_cfuns_ext(env, NULL, cfuns);
}

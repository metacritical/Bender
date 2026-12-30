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

#ifndef BENDER_COMPILE_H
#define BENDER_COMPILE_H

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "regalloc.h"
#endif

/* AI-authored internal verifier components. The second requires an immutable
 * descriptor whose instruction/scalar obligations have already been proved.
 * It is not a general verifier or a substitute for bender_native_matches. */
int bender_verify_symbolmap(const BenderFuncDef *def);
int bender_native_matches_proven_words(BenderFuncDef *def, const BenderNativeCode *code);

/* Levels for compiler warnings */
typedef enum {
    BENDER_C_LINT_RELAXED,
    BENDER_C_LINT_NORMAL,
    BENDER_C_LINT_STRICT
} BenderCompileLintLevel;

/* Kinds of variable shadowing for linting */
typedef enum {
    BENDERC_SHADOW_NONE,
    BENDERC_SHADOW_MACRO,
    BENDERC_SHADOW_GLOBAL_HIDES_GLOBAL,
    BENDERC_SHADOW_LOCAL_HIDES_GLOBAL,
    BENDERC_SHADOW_LOCAL_HIDES_LOCAL
} Shadowing;

/* Tags for some functions for the prepared inliner */
#define BENDER_FUN_DEBUG 1
#define BENDER_FUN_ERROR 2
#define BENDER_FUN_APPLY 3
#define BENDER_FUN_YIELD 4
#define BENDER_FUN_RESUME 5
#define BENDER_FUN_IN 6
#define BENDER_FUN_PUT 7
#define BENDER_FUN_LENGTH 8
#define BENDER_FUN_ADD 9
#define BENDER_FUN_SUBTRACT 10
#define BENDER_FUN_MULTIPLY 11
#define BENDER_FUN_DIVIDE 12
#define BENDER_FUN_BAND 13
#define BENDER_FUN_BOR 14
#define BENDER_FUN_BXOR 15
#define BENDER_FUN_LSHIFT 16
#define BENDER_FUN_RSHIFT 17
#define BENDER_FUN_RSHIFTU 18
#define BENDER_FUN_BNOT 19
#define BENDER_FUN_GT 20
#define BENDER_FUN_LT 21
#define BENDER_FUN_GTE 22
#define BENDER_FUN_LTE 23
#define BENDER_FUN_EQ 24
#define BENDER_FUN_NEQ 25
#define BENDER_FUN_PROP 26
#define BENDER_FUN_GET 27
#define BENDER_FUN_NEXT 28
#define BENDER_FUN_MODULO 29
#define BENDER_FUN_REMAINDER 30
#define BENDER_FUN_CMP 31
#define BENDER_FUN_CANCEL 32
#define BENDER_FUN_DIVIDE_FLOOR 33
#define BENDER_FUN_LAZYSEQP 34 /* AI-authored: lazy-seq?, JOP_IS_LAZY_SEQ */

/* Compiler typedefs */
typedef struct BenderCompiler BenderCompiler;
typedef struct FormOptions FormOptions;
typedef struct SlotTracker SlotTracker;
typedef struct BenderScope BenderScope;
typedef struct BenderSlot BenderSlot;
typedef struct BenderFopts BenderFopts;
typedef struct BenderFunOptimizer BenderFunOptimizer;
typedef struct BenderSpecial BenderSpecial;
typedef struct BenderRetainedDef BenderRetainedDef;
typedef struct BenderNumericHint BenderNumericHint;
typedef struct BenderWpoBinding BenderWpoBinding;
typedef struct BenderWpoFunction BenderWpoFunction;
typedef struct BenderSsaFunction BenderSsaFunction;

typedef enum {
    BENDERC_WPO_BIND,
    BENDERC_WPO_READ,
    BENDERC_WPO_WRITE
} BenderWpoBindingKind;

/* AI-authored compiler-only candidates; independent of analysis retention. */
struct BenderNumericHint {
    BenderFuncDef *child;
    Bender hint;
};

struct BenderRetainedDef {
    BenderScope *scope; /* Live scope only; cleared at finalization or pop. */
    BenderFuncDef *parent;
    BenderFuncDef *child;
    Bender hint;
    int profiled; /* Analysis-only observed exported binding. */
};

#define BENDER_SLOT_CONSTANT 0x10000
#define BENDER_SLOT_NAMED 0x20000
#define BENDER_SLOT_MUTABLE 0x40000
#define BENDER_SLOT_REF 0x80000
#define BENDER_SLOT_RETURNED 0x100000
#define BENDER_SLOT_DEP_NOTE 0x200000
#define BENDER_SLOT_DEP_WARN 0x400000
#define BENDER_SLOT_DEP_ERROR 0x800000
#define BENDER_SLOT_SPLICED 0x1000000

#define BENDER_SLOTTYPE_ANY 0xFFFF

/* A stack slot */
struct BenderSlot {
    Bender constant; /* If the slot has a constant value */
    int32_t index;
    int32_t envindex; /* -1 is local, positive number is an upvalue */
    uint32_t flags;
    int32_t ssa_value; /* Shadow value handle (0 = none), unrelated to index. */
};

#define BENDER_SCOPE_FUNCTION 1
#define BENDER_SCOPE_ENV 2
#define BENDER_SCOPE_TOP 4
#define BENDER_SCOPE_UNUSED 8
#define BENDER_SCOPE_CLOSURE 16
#define BENDER_SCOPE_WHILE 32

/* A symbol and slot pair */
typedef struct SymPair {
    BenderSlot slot;
    const uint8_t *sym;
    const uint8_t *sym2;
    int keep;
    int referenced; /* Has this value been used */
    uint32_t birth_pc;
    uint32_t death_pc;
    int declared; /* AI-authored: a var made by `declare`, not yet filled */
    int32_t wpo_binding; /* Index of the diagnostic declaration, or -1. */
    int32_t ssa_binding; /* Shadow declaration handle (0 = none). */
} SymPair;

typedef struct BenderEnvRef {
    int32_t envindex;
    BenderScope *scope;
} BenderEnvRef;

/* A lexical scope during compilation */
struct BenderScope {

    /* For debugging the compiler */
    const char *name;

    /* Scopes are doubly linked list */
    BenderScope *parent;
    BenderScope *child;

    /* Constants for this funcdef */
    Bender *consts;

    /* Map of symbols to slots. Use a simple linear scan for symbols. */
    SymPair *syms;

    /* FuncDefs */
    BenderFuncDef **defs;

    /* Register allocator */
    BendercRegisterAllocator ra;

    /* Upvalue allocator */
    BendercRegisterAllocator ua;

    /* Referenced closure environments. The values at each index correspond
     * to which index to get the environment from in the parent. The environment
     * that corresponds to the direct parent's stack will always have value 0. */
    BenderEnvRef *envs;

    int32_t bytecode_start;
    int flags;

    uint32_t wpo_scope_id;
    int32_t wpo_function;
    int32_t wpo_record_start;
    int32_t ssa_function; /* Shadow graph index, or -1 in discarded code. */
    int32_t ssa_locals_start; /* Shadow mutable bindings on entry to this scope. */
    struct BenderSsaWhile *ssa_while; /* Active shadow body for this while scope. */

    /* AI-authored self tail jumps (compile_selftail.c): the fn's self slot
     * (-1 when not eligible), its fixed arity and the loop header pc. */
    int32_t selftail_slot;
    int32_t selftail_arity;
    int32_t selftail_header;
    int32_t recur_arity; /* -1 for synthetic or variable-arity functions. */
};

/* Compilation state */
struct BenderCompiler {

    /* Pointer to current scope */
    BenderScope *scope;

    uint32_t *buffer;
    BenderSourceMapping *mapbuffer;

    /* Hold the environment */
    BenderTable *env;

    /* Name of source to attach to generated functions */
    const uint8_t *source;

    /* The result of compilation */
    BenderCompileResult result;

    /* Keep track of where we are in the source */
    BenderSourceMapping current_mapping;

    /* Prevent unbounded recursion */
    int recursion_guard;

    /* Collect linting results */
    BenderArray *lints;

    /* Pinned Bender values. The compiler stashes values (macroexpansion
     * results, and anything else held across nested allocations) in C
     * structs that the collector cannot see. Everything pushed here is
     * rooted for the whole compilation; the array itself is gcrooted in
     * benderc_init and unrooted in benderc_deinit. See benderc_pin. */
    BenderArray *pins;

    /* Compiler-only, GC-marked identities; never serialized on FuncDefs. */
    BenderRetainedDef *retained_defs;
    BenderNumericHint *numeric_hints;
    int retain_hinted_exports_for_analysis;

    /* Opt-in WPO evidence from emission. The sink and names are pinned. */
    BenderArray *wpo_bindings;
    BenderWpoBinding *wpo_records;
    BenderWpoFunction *wpo_functions;
    uint32_t wpo_next_scope_id;
    BenderArray *ssa_sink;
    BenderSsaFunction *ssa_functions;
    BenderFuncDef **ssa_defs; /* Traced identities for matching the final tree. */
    int32_t ssa_next_binding;
    int32_t ssa_value_count;
    int ssa_function_limit;

    /* Cached version of (dyn *redef*) and (dyn *optimize*) */
    int is_redef;
    int32_t optimize;

    /* AI-authored (bytecode increment 1): nonzero restores the pre-increment
     * code generator byte-for-byte (env BENDER_CODEGEN_LEGACY=1 or a truthy
     * :legacy-codegen key in the compile environment). */
    int legacy_codegen;

    /* AI-authored (bytecode increment 2): nonzero emits the one-argument
     * call superinstructions (src/core/superops.c). Off under the legacy
     * switch and under BENDER_CODEGEN_SUPEROPS=0. */
    int superop_codegen;

    /* AI-authored (bytecode increment 3): nonzero compiles if/while
     * conditions in control context (codegen generation 3, which also
     * selects the kill-aware dead-store pass). Off under
     * BENDER_CODEGEN_COALESCE=0, :no-coalesce-codegen and the switches
     * above. */
    int ctlcond_codegen;

    /* AI-authored (bytecode increment 1, item c): slot index that the next
     * def/var leaf may name in place instead of copying, or -1. */
    int32_t def_coalesce_index;

    /* Link for the VM's compiler stack (Phase 2a root discipline). While
     * a compilation is active, the collector walks live scopes through
     * this chain to mark values held in compiler C structs. Pushed in
     * benderc_init, popped in benderc_deinit. */
    BenderCompiler *compiler_next;
};

#define BENDER_FOPTS_TAIL 0x10000
#define BENDER_FOPTS_HINT 0x20000
#define BENDER_FOPTS_DROP 0x40000
#define BENDER_FOPTS_ACCEPT_SPLICE 0x80000

/* Options for compiling a single form */
struct BenderFopts {
    BenderCompiler *compiler;
    BenderSlot hint;
    uint32_t flags; /* bit set of accepted primitive types */
};

/* Get the default form options */
BenderFopts benderc_fopts_default(BenderCompiler *c);

/* For optimizing builtin normal functions. */
struct BenderFunOptimizer {
    int (*can_optimize)(BenderFopts opts, BenderSlot *args);
    BenderSlot(*optimize)(BenderFopts opts, BenderSlot *args);
};

/* A grouping of a named special and the corresponding compiler fragment */
struct BenderSpecial {
    const char *name;
    BenderSlot(*compile)(BenderFopts opts, int32_t argn, const Bender *argv);
};

/****************************************************/

/* Get an optimizer if it exists, otherwise NULL */
const BenderFunOptimizer *benderc_funopt(uint32_t flags);

/* Get a special. Return NULL if none exists */
const BenderSpecial *benderc_special(const uint8_t *name);

#define BENDER_DEFFLAG_NO_SHADOWCHECK 1
#define BENDER_DEFFLAG_NO_UNUSED 2
/* AI-authored: the binding is a `declare`d var a later def may fill. */
#define BENDER_DEFFLAG_DECLARED 4

void benderc_freeslot(BenderCompiler *c, BenderSlot s);
void benderc_nameslot(BenderCompiler *c, const uint8_t *sym, BenderSlot s, uint32_t flags, int32_t ssa_binding);
BenderSlot benderc_farslot(BenderCompiler *c);

/* Throw away some code after checking that it is well formed. */
void benderc_throwaway(BenderFopts opts, Bender x);

/* Get a target slot for emitting an instruction. Will always return
 * a local slot. */
BenderSlot benderc_gettarget(BenderFopts opts);

/* Get a bunch of slots for function arguments */
BenderSlot *benderc_toslots(BenderCompiler *c, const Bender *vals, int32_t len);

/* Get a bunch of slots for function arguments */
BenderSlot *benderc_toslotskv(BenderCompiler *c, Bender ds);

/* Push slots loaded via benderc_toslots. */
int32_t benderc_pushslots(BenderCompiler *c, BenderSlot *slots);

/* Free slots loaded via benderc_toslots */
void benderc_freeslots(BenderCompiler *c, BenderSlot *slots);

/* Generate the return instruction for a slot. */
BenderSlot benderc_return(BenderCompiler *c, BenderSlot s);

/* Store an error */
void benderc_error(BenderCompiler *c, const uint8_t *m);
void benderc_cerror(BenderCompiler *c, const char *m);

/* Linting */
void benderc_lintf(BenderCompiler *C, BenderCompileLintLevel level, const char *format, ...);

/* Dispatch to correct form compiler */
BenderSlot benderc_value(BenderFopts opts, Bender x);

/* Pin a Bender value for the duration of the compilation (Phase 2a root
 * discipline). Use for values held in C structs across nested allocations
 * (and therefore collections), e.g. macroexpansion results consumed
 * element-by-element by the emitter. */
void benderc_pin(BenderCompiler *c, Bender x);
void benderc_optimize_funcdef(BenderCompiler *c, BenderFuncDef *def);

/* Push and pop from the scope stack */
void benderc_scope(BenderScope *s, BenderCompiler *c, int flags, const char *name);
void benderc_popscope(BenderCompiler *c);
void benderc_popscope_keepslot(BenderCompiler *c, BenderSlot retslot);
BenderFuncDef *benderc_pop_funcdef(BenderCompiler *c, BenderString name);

/* Create a destroy slot */
BenderSlot benderc_cslot(Bender x);

/* Search for a symbol, and mark any found symbols as "used" for dead code elimination and linting */
BenderSlot benderc_resolve(BenderCompiler *c, const uint8_t *sym, BenderWpoBindingKind use);

/* Check if a symbol is already in scope for shadowing lints */
Shadowing benderc_shadowcheck(BenderCompiler *c, const uint8_t *sym);

/* Inlining. We can do inling both from bytecode and from our frontend */
uint32_t *bender_bytecode_inline_chunk(BenderFuncDef *idef,
                                      int32_t dest_slot, uint32_t slot_delta, uint32_t const_delta);

/* Explicit bounded diagnostic only; no compiler/runtime permission. */
Bender bender_bytecode_inventory(BenderFunction *function, int recurse);

/* Bytecode optimization */
void bender_bytecode_optimize(BenderFuncDef *def, int32_t level);
void bender_bytecode_optimize_for_analysis(BenderFuncDef *def, int32_t level,
                                         const BenderRetainedDef *retained, int32_t count);

#endif

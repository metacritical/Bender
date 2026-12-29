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

/* AI-authored module split: funcdef finalization: bender_def_addflags and
 * benderc_pop_funcdef (constants, child defs, bytecode, sourcemap, closure
 * bitset, symbol map). Moved verbatim from src/core/compile.c (behavior-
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

/* Add function flags to bender functions */
void bender_def_addflags(BenderFuncDef *def) {
    int32_t set_flags = 0;
    int32_t unset_flags = 0;
    /* pos checks */
    if (def->name)              set_flags |= BENDER_FUNCDEF_FLAG_HASNAME;
    if (def->source)            set_flags |= BENDER_FUNCDEF_FLAG_HASSOURCE;
    if (def->defs)              set_flags |= BENDER_FUNCDEF_FLAG_HASDEFS;
    if (def->environments)      set_flags |= BENDER_FUNCDEF_FLAG_HASENVS;
    if (def->sourcemap)         set_flags |= BENDER_FUNCDEF_FLAG_HASSOURCEMAP;
    if (def->closure_bitset)    set_flags |= BENDER_FUNCDEF_FLAG_HASCLOBITSET;
    if (def->named_args_count)  set_flags |= BENDER_FUNCDEF_FLAG_NAMEDARGS;
    /* negative checks */
    if (!def->name)             unset_flags |= BENDER_FUNCDEF_FLAG_HASNAME;
    if (!def->source)           unset_flags |= BENDER_FUNCDEF_FLAG_HASSOURCE;
    if (!def->defs)             unset_flags |= BENDER_FUNCDEF_FLAG_HASDEFS;
    if (!def->environments)     unset_flags |= BENDER_FUNCDEF_FLAG_HASENVS;
    if (!def->sourcemap)        unset_flags |= BENDER_FUNCDEF_FLAG_HASSOURCEMAP;
    if (!def->closure_bitset)   unset_flags |= BENDER_FUNCDEF_FLAG_HASCLOBITSET;
    if (!def->named_args_count) unset_flags |= BENDER_FUNCDEF_FLAG_NAMEDARGS;
    /* Update flags */
    def->flags |= set_flags;
    def->flags &= ~unset_flags;
}

/* Compile a funcdef */
/* Once the various other settings of the FuncDef have been tweaked,
 * call bender_def_addflags to set the proper flags for the funcdef */
BenderFuncDef *benderc_pop_funcdef(BenderCompiler *c, BenderString name) {
    BenderScope *scope = c->scope;
    BenderFuncDef *def = bender_funcdef_alloc();
    for (int32_t i = 0; i < bender_v_count(c->retained_defs); i++) {
        if (c->retained_defs[i].scope == scope) {
            int found = 0;
            for (int32_t j = 0; j < bender_v_count(scope->defs); j++) {
                if (scope->defs[j] == c->retained_defs[i].child) {
                    c->retained_defs[i].parent = def;
                    found = 1;
                    break;
                }
            }
            /* Clear even on failure: this address is transient stack storage. */
            c->retained_defs[i].scope = NULL;
            if (!found)
                bender_eprintf("analysis retention refused: hinted child missing from finalized scope %s\n",
                              scope->name);
        }
    }
    def->slotcount = scope->ra.max + 1;

    bender_assert(scope->flags & BENDER_SCOPE_FUNCTION, "expected function scope");

    /* Copy envs */
    def->environments_length = bender_v_count(scope->envs);
    def->environments = bender_malloc(sizeof(int32_t) * def->environments_length);
    for (int32_t i = 0; i < def->environments_length; i++) {
        def->environments[i] = scope->envs[i].envindex;
    }

    def->constants_length = bender_v_count(scope->consts);
    def->constants = bender_v_flatten(scope->consts);

    def->defs_length = bender_v_count(scope->defs);
    def->defs = bender_v_flatten(scope->defs);

    /* Copy bytecode (only last chunk) */
    def->bytecode_length = bender_v_count(c->buffer) - scope->bytecode_start;
    if (def->bytecode_length) {
        size_t s = sizeof(int32_t) * (size_t) def->bytecode_length;
        def->bytecode = bender_malloc(s);
        if (NULL == def->bytecode) {
            BENDER_OUT_OF_MEMORY;
        }
        safe_memcpy(def->bytecode, c->buffer + scope->bytecode_start, s);
        bender_v__cnt(c->buffer) = scope->bytecode_start;
        if (NULL != c->mapbuffer && c->source) {
            size_t s = sizeof(BenderSourceMapping) * (size_t) def->bytecode_length;
            def->sourcemap = bender_malloc(s);
            if (NULL == def->sourcemap) {
                BENDER_OUT_OF_MEMORY;
            }
            safe_memcpy(def->sourcemap, c->mapbuffer + scope->bytecode_start, s);
            bender_v__cnt(c->mapbuffer) = scope->bytecode_start;
        }
    }

    /* Get source from parser */
    def->source = c->source;

    def->arity = 0;
    def->min_arity = 0;
    def->flags = 0;
    /* Codegen generation stamp (see BENDER_FUNCDEF_FLAG_CODEGEN_MASK). The
     * legacy kill switch leaves the field 0, as before this increment. */
    if (!c->legacy_codegen)
        def->flags |= (int32_t)((uint32_t) benderc_codegen_generation(c) << BENDER_FUNCDEF_FLAG_CODEGEN_SHIFT);
    if (scope->flags & BENDER_SCOPE_ENV) {
        def->flags |= BENDER_FUNCDEF_FLAG_NEEDSENV;
    }

    /* Copy upvalue bitset */
    if (scope->ua.count) {
        /* Number of u32s we need to create a bitmask for all slots */
        int32_t slotchunks = ((def->slotcount - 1) >> 5) + 1;
        /* numchunks is min of slotchunks and scope->ua.count */
        int32_t numchunks = slotchunks > scope->ua.count ? scope->ua.count : slotchunks;
        uint32_t *chunks = bender_calloc(slotchunks, sizeof(uint32_t));
        if (NULL == chunks) {
            BENDER_OUT_OF_MEMORY;
        }
        memcpy(chunks, scope->ua.chunks, sizeof(uint32_t) * numchunks);
        /* fprintf(stderr, "slot chunks: %d, scope->ua.count: %d, numchunks: %d\n", slotchunks, scope->ua.count, numchunks); */
        /* Register allocator preallocates some registers [240-255, high 16 bits of chunk index 7], we can ignore those. */
        if (scope->ua.count > 7 && slotchunks > 7) chunks[7] &= 0xFFFFU;
        def->closure_bitset = chunks;
    }

    /* Capture symbol to local mapping */
    BenderSymbolMap *locals = NULL;

    /* Symbol -> upvalue mapping */
    BenderScope *top = c->scope;
    while (top->parent) top = top->parent;
    for (BenderScope *s = top; s != NULL; s = s->child) {
        for (int32_t j = 0; j < bender_v_count(scope->envs); j++) {
            BenderEnvRef ref = scope->envs[j];
            BenderScope *upscope = ref.scope;
            if (upscope != s) continue;
            for (int32_t i = 0; i < bender_v_count(upscope->syms); i++) {
                SymPair pair = upscope->syms[i];
                if (pair.sym2) {
                    BenderSymbolMap jsm;
                    jsm.birth_pc = UINT32_MAX;
                    jsm.death_pc = j; /* Use death_pc to encode environment index */
                    jsm.slot_index = pair.slot.index;
                    jsm.symbol = pair.sym2;
                    bender_v_push(locals, jsm);
                }
            }
        }
    }

    /* Symbol -> slot mapping */
    for (int32_t i = 0; i < bender_v_count(scope->syms); i++) {
        SymPair pair = scope->syms[i];
        if (pair.sym2) {
            BenderSymbolMap jsm;
            /* Check for unused symbols */
            if (pair.referenced == 0 && pair.sym) {
                benderc_lintf(c, BENDER_C_LINT_STRICT, "binding %q is unused", bender_wrap_symbol(pair.sym));
            }
            if (pair.death_pc == UINT32_MAX) {
                jsm.death_pc = def->bytecode_length;
            } else {
                jsm.death_pc = pair.death_pc - scope->bytecode_start;
            }
            /* Handle birth_pc == 0 correctly */
            if ((uint32_t) scope->bytecode_start > pair.birth_pc) {
                jsm.birth_pc = 0;
            } else {
                jsm.birth_pc = pair.birth_pc - scope->bytecode_start;
            }
            bender_assert(jsm.birth_pc <= jsm.death_pc, "birth pc after death pc");
            bender_assert(jsm.birth_pc < (uint32_t) def->bytecode_length, "bad birth pc");
            bender_assert(jsm.death_pc <= (uint32_t) def->bytecode_length, "bad death pc");
            jsm.slot_index = pair.slot.index;
            jsm.symbol = pair.sym2;
            bender_v_push(locals, jsm);
        }
    }
    def->symbolmap_length = bender_v_count(locals);
    def->symbolmap = bender_v_flatten(locals);
    if (def->symbolmap_length) def->flags |= BENDER_FUNCDEF_FLAG_HASSYMBOLMAP;

    /* Pop the scope */
    if (c->ssa_sink) benderc_ssa_finish(c, def);
    benderc_popscope(c);

    /* Add a name _before_ optimization for debugging */
    def->name = name;

#ifdef BENDER_DEBUG
    bender_verify(def);
#endif

    return def;
}

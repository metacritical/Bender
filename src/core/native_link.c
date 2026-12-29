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

/* AI-authored module split: native linkage installer
 * (bender_native_link_install). Moved verbatim from src/core/bytecode.c
 * (behavior-preserving refactor); see docs/internals/bytecode-module-map.md. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "compile.h"
#include "gc.h"
#include "util.h"
#include "vector.h"
#include "gc_gen_barrier.h"
#endif

/* AI-authored: link a generated Tier-A kernel wrapper onto an existing
 * definition (tools/callgraph.ben native-linked.jdn, installed by the
 * mkimage prelude). Imported-module call sites bake the function VALUE
 * as a constant, so renaming bindings cannot reach them; this rewrites
 * the definition in place, exactly as bender_ffi_alias_install does, so
 * every holder of `f` -- baked constants, table fields, captures made
 * before the image ran -- reaches the wrapper:
 *
 *   push/push2/push3 0 .. arity-1 ; ldc arity 0 ; tcall arity
 *
 * with BENDER_FUNCDEF_FLAG_FFI_ALIAS so the VM and loop executors call the
 * wrapper directly. Unlike the FFI tier the boxed body is NOT discarded:
 * the definition's contents move (struct copy = ownership transfer of
 * every malloc'd array; d gets fresh arrays, nothing is shared or freed
 * twice) into a fresh funcdef, wrapped as a standalone function and stored
 * as the VM-owned leaf original keyed by `wrapper`
 * (bender_native_leaf_install: travels with the heap in vm_save/load,
 * refused in isolated/strict heaps). The wrapper fetches it with
 * bender_native_leaf_original for every input its guards do not prove.
 * If that storage is refused the rewrite is undone before returning.
 * The rewritten definition keeps its name, source, arity bounds and first
 * source line (arity errors and profile/site identity stay the original's).
 *
 * Refused (returns 0, definition untouched): vararg, struct-arg,
 * named-arg, already-aliased, closures (environments) or nested
 * definitions, arity mismatches, empty bodies, and a wrapper that already
 * owns an original in this VM. The caller must guarantee no frame of `f`
 * is live: the generated installer only runs in the image prelude, before
 * any program code, and is sealed afterwards. */
BENDER_API int bender_native_link_install(BenderFunction *f, BenderCFunction wrapper,
                                        int32_t arity) {
    if (NULL == f || NULL == wrapper) return 0;
    BenderFuncDef *d = f->def;
    if (NULL == d) return 0;
    if (d->flags & (BENDER_FUNCDEF_FLAG_VARARG | BENDER_FUNCDEF_FLAG_STRUCTARG |
                    BENDER_FUNCDEF_FLAG_FFI_ALIAS | BENDER_FUNCDEF_FLAG_FFI_ALIAS_DECL))
        return 0;
    if (d->named_args_count != 0) return 0;
    if (arity < 0 || arity > 200) return 0;
    if (d->arity != arity || d->min_arity != arity || d->max_arity != arity) return 0;
    if (d->environments_length != 0 || d->defs_length != 0) return 0;
    if (NULL == d->bytecode || d->bytecode_length <= 0) return 0;
    if (bender_checktype(bender_native_leaf_original(wrapper), BENDER_FUNCTION)) return 0;
    int32_t nops = ((arity + 2) / 3) + 2;
    uint32_t *bc = bender_malloc(sizeof(uint32_t) * (size_t) nops);
    Bender *consts = bender_malloc(sizeof(Bender));
    BenderSourceMapping *sm = NULL;
    if (NULL == bc || NULL == consts) {
        BENDER_OUT_OF_MEMORY;
    }
    if (NULL != d->sourcemap) {
        sm = bender_malloc(sizeof(BenderSourceMapping) * (size_t) nops);
        if (NULL == sm) {
            BENDER_OUT_OF_MEMORY;
        }
        for (int32_t k = 0; k < nops; k++) sm[k] = d->sourcemap[0];
    }
    BenderFuncDef saved = *d;
    BenderFuncDef *o = bender_funcdef_alloc();
    {
        BenderGCObject keep = o->gc;
#ifdef BENDER_TTFX_SITE_PROFILE
        uint64_t keep_id = o->site_profile_id;
#endif
        *o = *d;
        o->gc = keep;
#ifdef BENDER_TTFX_SITE_PROFILE
        o->site_profile_id = keep_id;
#endif
    }
    o->native_code = NULL;
    o->native_attach_gen = 0;
    o->native_verified = NULL;
    o->native_known_code = NULL;
    o->native_known_registry_gen = 0;
    o->native_inline_epoch = 0;
    o->native_verified_epoch = 0;
    int32_t w = 0;
    int32_t off = 0;
    while (off < arity) {
        int32_t n = arity - off;
        if (n > 3) n = 3;
        if (n == 3) {
            bc[w++] = (uint32_t) JOP_PUSH_3 | ((uint32_t) off << 8) |
                      ((uint32_t)(off + 1) << 16) | ((uint32_t)(off + 2) << 24);
        } else if (n == 2) {
            bc[w++] = (uint32_t) JOP_PUSH_2 | ((uint32_t) off << 8) | ((uint32_t)(off + 1) << 16);
        } else {
            bc[w++] = (uint32_t) JOP_PUSH | ((uint32_t) off << 8);
        }
        off += n;
    }
    bc[w++] = (uint32_t) JOP_LOAD_CONSTANT | ((uint32_t) arity << 8);
    bc[w++] = (uint32_t) JOP_TAILCALL | ((uint32_t) arity << 8);
    consts[0] = bender_wrap_cfunction(wrapper);
    d->bytecode = bc;
    d->bytecode_length = w;
    d->constants = consts;
    d->constants_length = 1;
    d->sourcemap = sm;
    d->defs = NULL;
    d->defs_length = 0;
    d->environments = NULL;
    d->environments_length = 0;
    d->closure_bitset = NULL;
    d->symbolmap = NULL;
    d->symbolmap_length = 0;
    d->native_code = NULL;
    d->native_verified = NULL;
    d->native_known_code = NULL;
    d->native_known_registry_gen = 0;
    d->native_inline_epoch = 0;
    d->native_verified_epoch = 0;
    d->slotcount = arity + 1;
    bender_def_addflags(d);
    /* addflags does not manage the symbol-map bit; marshal reads it. */
    d->flags &= ~BENDER_FUNCDEF_FLAG_HASSYMBOLMAP;
    d->flags |= BENDER_FUNCDEF_FLAG_FFI_ALIAS;
    if (!bender_native_leaf_install(wrapper, bender_wrap_function(bender_thunk(o)))) {
        /* Undo: d gets its own arrays back, o is emptied so its eventual
         * collection frees nothing it no longer owns. */
        BenderGCObject g = d->gc;
#ifdef BENDER_TTFX_SITE_PROFILE
        uint64_t gid = d->site_profile_id;
#endif
        bender_free(bc);
        bender_free(consts);
        bender_free(sm);
        *d = saved;
        d->gc = g;
        /* AI-authored (G1 Step 5.4, review item 2): d takes its arrays back,
         * which may hold young values; an old d is logged. */
        bender_gc_gen_barrier_container(&d->gc);
#ifdef BENDER_TTFX_SITE_PROFILE
        d->site_profile_id = gid;
#endif
        o->bytecode = NULL;
        o->bytecode_length = 0;
        o->constants = NULL;
        o->constants_length = 0;
        o->sourcemap = NULL;
        o->defs = NULL;
        o->defs_length = 0;
        o->environments = NULL;
        o->environments_length = 0;
        o->closure_bitset = NULL;
        o->symbolmap = NULL;
        o->symbolmap_length = 0;
        return 0;
    }
    return 1;
}

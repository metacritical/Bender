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

/* AI-authored: shipping a native wrapper's boxed fallback across VMs.
 *
 * A native kernel wrapper (a cfunction) falls back to its VM-owned boxed
 * original (bender_native_leaf_original) for every input its guards do not
 * prove. Unsafe (same-process) marshalling of such a cfunction appends the
 * sending VM's original so that a VM receiving the wrapper for the first
 * time can install its own copy (LB_UNSAFE_CFUNCTION_ORIGINAL):
 *
 *   u32 (big endian) length, then a complete, self-contained marshal image
 *   of the original.
 *
 * The image is self-contained (its own marshal state): it neither refers to
 * objects marshalled earlier in the enclosing message nor can later parts
 * of the message refer into it. That is what lets the receiver build the
 * copy in a different allocation context from the rest of the message.
 *
 * The copy belongs to the VM, not to the fiber that happens to be
 * unmarshalling. A message is decoded under the receiving fiber's
 * attribution (bender_mb_unpack and channel unpacks set gc_alloc_ctx to the
 * receiver), and that fiber may be a strict, isolated-heap process. Built
 * there, the copy would carry BENDER_MEM_ISOLATED and installing it in the
 * VM-wide table would be an export from the isolated heap, so
 * bender_native_leaf_install refused it and the wrapper later panicked with
 * no fallback. The copy is therefore built as a host birth (no running
 * fiber, no attribution override: owner 0, global heap lists, no isolated
 * bit), exactly like objects created by the embedding host, and installed
 * in the same context.
 *
 * Why the VM-level table does not break isolation: the table and the copy
 * are shared-space objects, rooted by the VM (marked by global, scoped and
 * per-process collections alike) and never swept by a strict process's own
 * collections. The isolated process holds only the cfunction (an
 * immediate); calling it may read the shared original, which is an import
 * (allowed), and the original is a pure leaf function that stores nothing
 * into shared containers. Nothing in the copy can reference the isolated
 * heap, because the image is self-contained. The table already serves
 * isolated procs on the main VM, where the originals were installed at
 * image load. */

#ifndef BENDER_AMALG
#include "features.h"
#include <bender.h>
#include "state.h"
#include "util.h"
#include <string.h>
#endif

#define NATIVE_ORIGINAL_DEPTH(flags) (((flags) & 0xFFFF) + 1)

void bender_marshal_native_original(BenderBuffer *buf, Bender original, int flags) {
    int32_t at = buf->count;
    uint8_t len_bytes[4] = {0, 0, 0, 0};
    bender_buffer_push_bytes(buf, len_bytes, 4);
    bender_marshal(buf, original, NULL,
                   NATIVE_ORIGINAL_DEPTH(flags) | BENDER_MARSHAL_UNSAFE);
    uint32_t len = (uint32_t)(buf->count - at - 4);
    buf->data[at] = (uint8_t)(len >> 24);
    buf->data[at + 1] = (uint8_t)(len >> 16);
    buf->data[at + 2] = (uint8_t)(len >> 8);
    buf->data[at + 3] = (uint8_t) len;
}

const uint8_t *bender_unmarshal_native_original(BenderCFunction key,
        const uint8_t *data, const uint8_t *end, int flags) {
    if (end - data < 4) bender_panic("unexpected end of source");
    uint32_t len = ((uint32_t) data[0] << 24) | ((uint32_t) data[1] << 16) |
                   ((uint32_t) data[2] << 8) | (uint32_t) data[3];
    data += 4;
    if ((uint32_t)(end - data) < len) bender_panic("unexpected end of source");
    int decref = flags & BENDER_MARSHAL_DECREF;
    int nflags = NATIVE_ORIGINAL_DEPTH(flags) | BENDER_MARSHAL_UNSAFE | decref;
    BenderFiber *saved_ctx = bender_vm.gc_alloc_ctx;
    int ok = 1;
    BenderTryState ts;
    BenderSignal sig = bender_try(&ts);
    if (!sig) {
        /* Host birth: see the comment at the top of this file.
         * bender_restore puts the running fiber back. */
        Bender original = bender_unmarshal(data, len, nflags, NULL, NULL);
        { BenderFiber *dbg = bender_vm.gc_alloc_ctx ? bender_vm.gc_alloc_ctx : bender_vm.fiber; fprintf(stderr, "DBG mno strict=%d ctx=%p fiber=%p\n", dbg ? dbg->heap_strict : -1, (void*)bender_vm.gc_alloc_ctx, (void*)bender_vm.fiber); }
        /* A discard decode (DECREF) only releases references. Otherwise
         * the wrapper must end up with a fallback: install succeeds, or
         * keeps an already installed original. */
        fprintf(stderr, "DBG vm=%p key=%p had=%d\n", (void*)&bender_vm, (void*)key, bender_checktype(bender_native_leaf_original(key), BENDER_FUNCTION));
        if (!decref && !bender_native_leaf_install(key, original))
            ok = bender_checktype(bender_native_leaf_original(key), BENDER_FUNCTION);
        fprintf(stderr, "DBG ok=%d now=%d\n", ok, bender_checktype(bender_native_leaf_original(key), BENDER_FUNCTION));
    }
    bender_restore(&ts);
    bender_vm.gc_alloc_ctx = saved_ctx;
    if (sig) bender_signalv(sig, ts.payload);
    if (!ok) bender_panic("native wrapper boxed fallback could not be installed");
    return data + len;
}

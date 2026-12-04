/* AI-authored differential on the vendored buffer-rand! definition.
 * Compare every park (including its pending arguments), result/error, all
 * buffer bytes, and all RNG state words against an interpreter-only image. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

enum Mode {
    NORMAL, GROW, FOREIGN, BAD_RNG, GC_PRESSURE, LOW_MAXSTACK,
    REPLACE_DRAW, REPLACE_APPEND, CHANGE_ORDER, BAD_VALUE, SHORT_APPEND, SIGNED_ZERO,
    DUE_AT_PUSH, MODES
};
static unsigned events[2][3], observed_edits[MODES];
static unsigned replacements;

void fill_observe(int append, int status) {
    assert(status >= -1 && status <= 1);
    ++events[append][status + 1];
}

static Bender replacement(int32_t argc, Bender *argv) {
    ++replacements;
    return argc == 1 ? bender_wrap_number(-0.25) : argv[0];
}

static void print_value(Bender val) {
    switch (bender_type(val)) {
        case BENDER_STRING: printf(" str:%s", bender_unwrap_string(val)); break;
        case BENDER_KEYWORD: printf(" key:%s", bender_unwrap_keyword(val)); break;
        case BENDER_CFUNCTION:
            printf(" cfun:%s", bender_unwrap_cfunction(val) == replacement ? "replacement" :
                   (const char *)bender_to_string(val)); break;
        case BENDER_ABSTRACT: printf(" abstract:%s", bender_abstract_type(bender_unwrap_abstract(val))->name); break;
        case BENDER_BUFFER: printf(" buffer"); break;
        default: printf(" %016" PRIx64, bender_u64(val)); break;
    }
}

static void one(BenderFunction *fn, enum Mode mode, int credits, int grow_stack) {
    BenderFuncDef *d = fn->def;
    uint8_t backing[96] = {0};
    BenderBuffer *buf = mode == FOREIGN ? bender_pointer_buffer_unsafe(backing, sizeof(backing), 0)
                                        : bender_buffer(mode == GROW ? 4 : sizeof(backing));
    bender_gcroot(bender_wrap_buffer(buf));
    bender_buffer_push_u8(buf, 0xab); /* exercise an unaligned double append */
    BenderRNG *rng = bender_abstract(&bender_rng_type, sizeof(*rng));
    bender_gcroot(bender_wrap_abstract(rng));
    bender_rng_seed(rng, 1776);
    Bender args[] = {bender_wrap_buffer(buf), bender_wrap_integer(8),
                     mode == BAD_RNG ? bender_wrap_nil() : bender_wrap_abstract(rng)};
    BenderFiber *f = bender_fiber(fn, 64, 3, args);
    assert(f);
    bender_gcroot(bender_wrap_fiber(f));
    if (mode == LOW_MAXSTACK) f->maxstack = f->stackstart + 2;
    if (grow_stack) bender_fiber_setcapacity(f, f->stackstart + 1);
    printf("case mode %d credits %d growth %d\n", mode, credits, grow_stack);
    int edited = 0;
    replacements = 0;
    for (int turn = 0;; ++turn) {
        assert(turn < 300);
        bender_vm.quantum = credits != 0;
        bender_vm.quantum_inherit = turn && credits == 1 ? 4 : credits;
        if (mode == DUE_AT_PUSH && edited == 1) bender_vm.quantum_inherit = 1;
        if (mode == GC_PRESSURE) bender_vm.next_collection = SIZE_MAX / 2;
        Bender value;
        BenderSignal signal = bender_continue(f, bender_wrap_nil(), &value);
        if (mode == DUE_AT_PUSH && edited == 1) {
            /* The pending collection must precede the next (expiring) call poll. */
            assert(signal == BENDER_SIGNAL_INTERRUPT && !bender_native_gc_due());
            assert((*bender_fiber_frame(f)->pc & 255) == JOP_CALL);
            edited = 2;
        }
        printf("sig %d remaining %d flags %u result", signal, bender_vm.quantum_remaining, f->flags);
        print_value(value);
        printf(" buf %d/%d:", buf->count, buf->capacity);
        for (int i = 0; i < buf->count; ++i) printf("%02x", buf->data[i]);
        printf(" rng %08x %08x %08x %08x %08x calls %u\n",
               rng->a, rng->b, rng->c, rng->d, rng->counter, replacements);
        if (signal != BENDER_SIGNAL_INTERRUPT) break;
        BenderStackFrame *frame = bender_fiber_frame(f);
        assert(frame->func == fn);
        uint32_t w = *frame->pc;
        printf("park %td frame %d start %d top %d capacity %d locals",
               frame->pc - d->bytecode, f->frame, f->stackstart, f->stacktop, f->capacity);
        Bender *s = f->data + f->frame;
        for (int i = 0; i < d->slotcount; ++i) print_value(s[i]);
        printf(" pending");
        for (int i = f->stackstart; i < f->stacktop; ++i) print_value(f->data[i]);
        puts("");
        if (edited) continue;
        if ((w & 255) == JOP_CALL_1 && mode == REPLACE_DRAW) {
            s[(w >> 16) & 255] = bender_wrap_cfunction(replacement);
        } else if ((w & 255) == JOP_CALL && mode == REPLACE_APPEND) {
            s[w >> 16] = bender_wrap_cfunction(replacement);
        } else if ((w & 255) == JOP_CALL && mode == CHANGE_ORDER) {
            f->data[f->stackstart + 1] = bender_ckeywordv("be");
        } else if ((w & 255) == JOP_CALL && mode == BAD_VALUE) {
            f->data[f->stackstart + 2] = bender_wrap_nil();
        } else if ((w & 255) == JOP_CALL && mode == SHORT_APPEND) {
            assert(f->stacktop == f->stackstart + 3);
            --f->stacktop;
        } else if ((w & 255) == JOP_CALL && mode == SIGNED_ZERO) {
            f->data[f->stackstart + 2] = bender_wrap_number(-0.0);
        } else if ((w & 255) == JOP_CALL && mode == DUE_AT_PUSH) {
            assert(frame->pc >= d->bytecode + 2 && (frame->pc[-2] & 255) == JOP_PUSH_3);
            frame->pc -= 2;
            f->stacktop = f->stackstart;
        } else continue;
        ++observed_edits[mode];
        edited = 1;
        bender_collect();
        if (mode == DUE_AT_PUSH) bender_vm.next_collection = SIZE_MAX / 2;
    }
    if (edited && (mode == REPLACE_APPEND || mode == REPLACE_DRAW)) assert(replacements == 1);
    printf("next draw %016" PRIx64 "\n", bender_u64(bender_wrap_number(bender_rng_double(rng))));
    bender_gcunroot(bender_wrap_fiber(f));
    bender_gcunroot(bender_wrap_abstract(rng));
    bender_gcunroot(bender_wrap_buffer(buf));
}

int fill_proof(BenderTable *env) {
    Bender val = bender_table_get(env, bender_ckeywordv("fill-proof-target"));
    assert(bender_checktype(val, BENDER_FUNCTION));
    int native = getenv("FILL_PROOF_NATIVE") != NULL;
    if (!native) assert(!bender_native_registry_count());
    for (int mode = 0; mode < MODES; ++mode)
        for (int credits = 0; credits <= 8; ++credits)
            for (int growth = 0; growth <= 1; ++growth)
                one(bender_unwrap_function(val), mode, credits, growth);
    for (int mode = REPLACE_DRAW; mode < MODES; ++mode) assert(observed_edits[mode]);
    if (native) {
        for (int i = 0; i < 2; ++i) {
            assert(events[i][0] && events[i][1] && events[i][2]);
            fprintf(stderr, "%s: parks=%u refusals=%u hits=%u\n",
                    i ? "append" : "draw", events[i][0], events[i][1], events[i][2]);
        }
    }
    return 0;
}

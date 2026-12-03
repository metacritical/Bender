/* AI-authored test host only. Private state is used to set an exact budget,
 * force major pressure and inspect suspended frames, never in generated C. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>

static Bender subject;
static unsigned hits, writes, gc_exits;
void clip_observe(int event) {
    if (event == 0) ++hits;
    if (event == 1) ++writes;
    if (event == 2) ++gc_exits;
}

static void value(Bender x) {
    BenderType t = bender_type(x);
    printf(" %d", t);
    if (t == BENDER_NUMBER) printf(":%016" PRIx64, bender_u64(x));
    else if (t == BENDER_BOOLEAN) printf(":%d", (int)bender_unwrap_boolean(x));
    else if (t == BENDER_STRING) printf(":%s", bender_unwrap_string(x));
    else if (t == BENDER_KEYWORD) printf(":%s", bender_unwrap_keyword(x));
    else if (t == BENDER_ARRAY || t == BENDER_TUPLE)
        printf(":%s", bender_equals(x, subject) ? "subject" : "other");
}

int clip_proof(BenderTable *env) {
    int native = getenv("CLIP_OBSERVE") != NULL;
    if (!native) assert(!bender_native_registry_count());
    for (int which = 0; which < 2; ++which) {
        Bender v = bender_table_get(env, bender_ckeywordv(which ? "clip-floor" : "clip-cap"));
        assert(bender_checktype(v, BENDER_FUNCTION));
        BenderFunction *fn = bender_unwrap_function(v);
        if (!native) assert(!fn->def->native_code);
        for (int mode = 0; mode < 16; ++mode) for (int q = 2; q <= 9; ++q) {
            BenderArray *a = bender_array(12);
            Bender cap = bender_wrap_number(0);
            for (int i = 0; i < 12; ++i) {
                double x = mode == 1 ? 0 : mode == 9 || mode == 5 || mode == 13 ? (which ? -1 : 1) : (i % 3 - 1);
                Bender el = bender_wrap_number(x);
                if (mode == 2 && i == 5) el = bender_ckeywordv("mixed");
                if (mode == 3 && i < 4) el = bender_wrap_number(((double[]){-0.0, NAN, INFINITY, -INFINITY}[i]));
                bender_array_push(a, el);
            }
            bender_gcroot(bender_wrap_array(a));
            subject = mode == 5 ? bender_wrap_tuple(bender_tuple_n(a->data, a->count)) : bender_wrap_array(a);
            if (mode == 7) cap = bender_ckeywordv("dynamic-limit");
            if (mode == 14) cap = bender_wrap_number(INFINITY);
            bender_gcroot(subject);
            Bender args[] = {which ? cap : subject, which ? subject : cap,
                             bender_wrap_number(mode == 4 ? 13 : mode == 10 ? -1 : mode == 11 ? 5.5 : 12)};
            BenderFiber *f = bender_fiber(fn, 64, 3, args);
            bender_gcroot(bender_wrap_fiber(f));
            printf("case %d %d %d\n", which, mode, q);
            for (int resume = 0;; ++resume) {
                assert(resume < 120);
                if (mode == 9) bender_vm.next_collection = SIZE_MAX / 2;
                bender_vm.quantum = 1;
                /* A constant one-credit budget cannot pass a poll. Include
                 * the one-credit park, then give it the normal resume budget. */
                bender_vm.quantum_inherit = mode == 13 && !resume ? 1 : q;
                Bender result;
                uint64_t fp = 0;
                unsigned before = hits;
                if (mode == 15) {
                    __asm__ volatile("mrs %0, fpcr" : "=r"(fp));
                    uint64_t nondefault = fp | (UINT64_C(1) << 24); /* FZ */
                    __asm__ volatile("msr fpcr, %0\nisb" :: "r"(nondefault) : "memory");
                }
                BenderSignal sig = bender_continue(f, bender_wrap_nil(), &result);
                if (mode == 15) {
                    __asm__ volatile("msr fpcr, %0\nisb" :: "r"(fp) : "memory");
                    assert(hits == before);
                }
                printf("sig %d remaining %d", sig, bender_vm.quantum_remaining);
                if (mode == 9)
                    printf(" pressure %d", bender_vm.next_collection >= SIZE_MAX / 2);
                if (sig == BENDER_SIGNAL_INTERRUPT || sig == BENDER_SIGNAL_ERROR) {
                    printf(" flags %u top %d start %d", (unsigned)f->flags, f->stacktop, f->stackstart);
                    for (int off = f->frame; off;) {
                        BenderStackFrame *fr = bender_stack_frame(f->data + off);
                        assert(fr->func == fn);
                        printf(" frame %d pc %td flags %d", off, fr->pc - fn->def->bytecode, fr->flags);
                        for (int j = 0; j < fn->def->slotcount; ++j) value(f->data[off+j]);
                        off = fr->prevframe;
                    }
                    for (int j = f->stackstart; j < f->stacktop; ++j) value(f->data[j]);
                }
                value(result);
                for (int j = 0; j < a->count; ++j) value(a->data[j]);
                puts("");
                if (sig != BENDER_SIGNAL_INTERRUPT) break;
                if (resume == 0 && mode == 6) {
                    for (int j = 0; j < 40; ++j) bender_array_push(a, bender_wrap_number(j));
                    a->data[5] = bender_wrap_number(3.5);
                    bender_collect();
                }
                if (resume == 0 && mode == 8) bender_array_setcount(a, 2);
                if (resume == 0 && mode == 12)
                    f->data[f->frame+3] = bender_wrap_number(-0.5);
                if (resume == 0 && mode == 13) {
                    assert(bender_stack_frame(f->data + f->frame)->pc == fn->def->bytecode + (which ? 4 : 3));
                    /* A resume after movn must use the live saved key, even
                     * when it causes a growing PUT and a VM handoff. */
                    if (which) f->data[f->frame + 5] = bender_wrap_integer(16);
                    f->data[f->frame + 4] = bender_wrap_nil();
                }
            }
            bender_gcunroot(bender_wrap_fiber(f));
            bender_gcunroot(subject);
            bender_gcunroot(bender_wrap_array(a));
        }
    }
    if (native) {
        fprintf(stderr, "array-clip: %u entries, %u committed writes, %u post-PUT GC exits\n",
                hits, writes, gc_exits);
        assert(hits && writes && gc_exits);
    }
    return 0;
}

/* AI-authored exact-state oracle for the unchanged vendored matmul!. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <float.h>
#include <inttypes.h>
#include <stdio.h>

enum {
    FINITE, ALL_ALIAS, INPUT_ALIAS, OUTPUT_ALIAS, SHORT_OUTPUT, SHORT_INPUT,
    MIXED, NONFINITE, PRODUCT_OVERFLOW, SUM_OVERFLOW, FRACTIONAL, NEGATIVE_ZERO,
    GC_PRESSURE, CHANGE_AFTER_PARK, MIXED_AFTER_PARK, NONDEFAULT_FP, MODE_COUNT
};

static const char *const mode_names[] = {
    "finite", "all-alias", "input-alias", "output-alias", "short-output", "short-input",
    "mixed", "nonfinite", "product-overflow", "sum-overflow", "fractional", "negative-zero",
    "gc-pressure", "change-after-park", "mixed-after-park", "nondefault-fp"
};
static unsigned entries, writes, collections, parks[3];
static BenderArray *arrays[3];

extern int affine_check_guard(Bender, int32_t, int32_t *);

static void float_guard_proof(void) {
    const double rejected[] = {-0.0, 0.5, 3.5, -1.0, 46341.0, INFINITY, NAN};
    uint64_t before, after;
    __asm__ volatile("mrs %0, fpsr\nmsr fpsr, xzr" : "=r"(before) :: "memory");
    int32_t value;
    for (unsigned i = 0; i < sizeof(rejected) / sizeof(*rejected); ++i)
        assert(!affine_check_guard((Bender){.number = rejected[i]}, 46340, &value));
    assert(affine_check_guard((Bender){.number = 0.0}, 46340, &value) && value == 0);
    assert(affine_check_guard((Bender){.number = 46340.0}, 46340, &value) && value == 46340);
    __asm__ volatile("mrs %0, fpsr\nmsr fpsr, %1" : "=&r"(after) : "r"(before) : "memory");
    assert(after == 0);
}

void affine_observe(int event) {
    if (event == 0) ++entries;
    else if (event == 1) ++writes;
    else if (event == 2) ++collections;
    else ++parks[event - 3];
}

static void value(Bender x) {
    BenderType type = bender_type(x);
    if (type == BENDER_STRING) {
        /* Errors may contain the same source path; compare them byte for byte. */
        printf(" string:%s", bender_unwrap_string(x));
    } else if (type == BENDER_KEYWORD) {
        printf(" key:%s", bender_unwrap_keyword(x));
    } else if (type == BENDER_ARRAY) {
        BenderArray *a = bender_unwrap_array(x);
        int id = 0;
        while (id < 3 && arrays[id] != a) ++id;
        assert(id < 3);
        printf(" array:%d", id);
    } else {
        assert(type == BENDER_NIL || type == BENDER_NUMBER || type == BENDER_BOOLEAN);
        printf(" %016" PRIx64, bender_u64(x));
    }
}

static void snapshot(BenderFiber *f, BenderFunction *fn, BenderSignal sig, Bender result) {
    printf("sig %d remain %d", sig, bender_vm.quantum_remaining);
    if (sig == BENDER_SIGNAL_INTERRUPT || sig == BENDER_SIGNAL_ERROR) {
        printf(" flags %u top %d start %d", (unsigned)f->flags, f->stacktop, f->stackstart);
        for (int off = f->frame; off;) {
            BenderStackFrame *fr = bender_stack_frame(f->data + off);
            assert(fr->func == fn);
            printf(" frame %d pc %td flags %d", off, fr->pc - fn->def->bytecode, fr->flags);
            for (int s = 0; s < fn->def->slotcount; ++s) value(f->data[off + s]);
            off = fr->prevframe;
        }
        for (int s = f->stackstart; s < f->stacktop; ++s) value(f->data[s]);
    }
    value(result);
    for (int a = 0; a < 3; ++a) {
        printf(" count %d", arrays[a]->count);
        for (int j = 0; j < arrays[a]->count; ++j) value(arrays[a]->data[j]);
    }
    puts("");
}

static void one_case(BenderFunction *fn, int n, int q, int mode) {
    for (int a = 0; a < 3; ++a) {
        int count = n * n;
        if (mode == SHORT_OUTPUT && a == 0) count = 0;
        if (mode == SHORT_INPUT && a == 2 && count) --count;
        arrays[a] = bender_array(count);
        bender_gcroot(bender_wrap_array(arrays[a]));
        for (int j = 0; j < count; ++j) {
            double x = ((j * 5 + 7 * a) % 13 - 6) * 0.25;
            if ((j + a) % 8 == 0) x = -0.0;
            if (mode == PRODUCT_OVERFLOW) x = a == 1 ? DBL_MAX : 2.0;
            if (mode == SUM_OVERFLOW) x = a == 1 ? 1.0 : DBL_MAX;
            bender_array_push(arrays[a], bender_wrap_number(x));
        }
    }
    if (n >= 2 && mode == MIXED) arrays[2]->data[n - 1] = bender_ckeywordv("mixed");
    if (n >= 2 && mode == NONFINITE) {
        arrays[1]->data[n * n - 1] = bender_wrap_number(INFINITY);
        arrays[2]->data[0] = bender_wrap_number(-INFINITY);
        arrays[2]->data[1] = bender_wrap_number(NAN);
    }
    double width = n;
    if (mode == FRACTIONAL) width -= 0.5;
    if (mode == NEGATIVE_ZERO) width = -0.0;
    Bender args[] = {
        bender_wrap_array(arrays[0]),
        bender_wrap_array(arrays[mode == ALL_ALIAS ? 0 : 1]),
        bender_wrap_array(arrays[mode == ALL_ALIAS || mode == OUTPUT_ALIAS ? 0 : mode == INPUT_ALIAS ? 1 : 2]),
        bender_wrap_number(width)
    };
    BenderFiber *f = bender_fiber(fn, 64, 4, args);
    assert(f);
    bender_gcroot(bender_wrap_fiber(f));
    printf("case %s %d %d\n", mode_names[mode], n, q);
    int changed = 0;
    for (int resume = 0;; ++resume) {
        assert(resume < 2000);
        if (mode == GC_PRESSURE) bender_vm.next_collection = SIZE_MAX / 2;
        bender_vm.quantum = 1;
        bender_vm.quantum_inherit = q == 1 && resume ? 5 : q;
        if (q == 0) bender_vm.quantum = 0;
        uint64_t fp = 0;
        unsigned before = entries;
        if (mode == NONDEFAULT_FP) {
            __asm__ volatile("mrs %0, fpcr" : "=r"(fp));
            uint64_t fz = fp | (UINT64_C(1) << 24);
            __asm__ volatile("msr fpcr, %0\nisb" :: "r"(fz) : "memory");
        }
        Bender result;
        BenderSignal sig = bender_continue(f, bender_wrap_nil(), &result);
        if (mode == NONDEFAULT_FP) {
            __asm__ volatile("msr fpcr, %0\nisb" :: "r"(fp) : "memory");
            assert(entries == before);
        }
        snapshot(f, fn, sig, result);
        if (sig != BENDER_SIGNAL_INTERRUPT) break;
        int at_first_read = bender_fiber_frame(f)->pc == fn->def->bytecode + AFFINE_PROOF_READ;
        if (mode == CHANGE_AFTER_PARK && !changed && at_first_read) {
            /* The first suspended inner iteration already has live indices.
             * Move backing storage, introduce a new value, and force GC. */
            for (int i = 0; i < 40; ++i) bender_array_push(arrays[2], bender_wrap_number(i));
            arrays[2]->data[n - 1] = bender_wrap_number(42.5);
            bender_collect();
            changed = 1;
        }
        if (mode == MIXED_AFTER_PARK && !changed && at_first_read) {
            unsigned key_slot = *bender_fiber_frame(f)->pc >> 24;
            int32_t index = bender_unwrap_integer(f->data[f->frame + key_slot]);
            bender_putindex(bender_wrap_array(arrays[0]), index, bender_ckeywordv("mixed-left"));
            changed = 1;
        }
    }
    bender_gcunroot(bender_wrap_fiber(f));
    for (int a = 0; a < 3; ++a) bender_gcunroot(bender_wrap_array(arrays[a]));
}

int affine_proof(BenderTable *env) {
    float_guard_proof();
    int audit = getenv("AFFINE_AUDIT") != NULL;
    Bender v = bender_table_get(env, bender_ckeywordv("affine-matmul"));
    assert(bender_checktype(v, BENDER_FUNCTION));
    BenderFunction *fn = bender_unwrap_function(v);
    if (!audit) assert(!bender_native_registry_count() && !fn->def->native_code);
    const int sizes[] = {0, 1, 2, 4};
    for (int mode = 0; mode < MODE_COUNT; ++mode)
        for (unsigned s = 0; s < sizeof(sizes) / sizeof(*sizes); ++s)
            for (int q = 0; q <= 10; ++q) one_case(fn, sizes[s], q, mode);
    one_case(fn, 10, 0, FINITE);
    one_case(fn, 20, 0, FINITE);
    if (audit) {
        fprintf(stderr, "affine: %u entries, %u writes, %u collections, %u/%u/%u parks\n",
                entries, writes, collections, parks[0], parks[1], parks[2]);
        assert(entries && writes && collections && parks[0] && parks[1] && parks[2]);
    }
    return 0;
}

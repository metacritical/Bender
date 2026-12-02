/* AI-authored between-invocation replay on the normal VM. The two functions
 * have different definitions; neither descriptor is changed on resume. */
#include "state.h"
#include "fiber.h"
#include "desktop-unit.h"
#include "witness.h"
#include <assert.h>
#include <dlfcn.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum Kind { RECIPROCAL, ARITHMETIC, CROSS_LIMIT };
enum Stimulus { QUANTUM, PRESET, PRESET_ON_RESUME, LAST_CREDIT, FULL_STRIP };
enum { FORCE_BUDGET = 200, STRIP_WIDTH = 128 };

typedef struct {
    const char *name;
    double a, b, z;
    int budget;
    enum Stimulus stimulus;
    unsigned divides;
} Case;

typedef struct {
    BenderSignal signal;
    Bender out;
    int32_t remaining, pc;
    uint32_t word, resume_flags;
    unsigned slots;
    const Bender *data;
} Slice;

static Bender load_fn(BenderTable *env, const char *path) {
    uint8_t source[4096];
    FILE *fp = fopen(path, "rb");
    assert(fp);
    size_t size = fread(source, 1, sizeof source, fp);
    assert(feof(fp) && !ferror(fp) && !fclose(fp));
    Bender fn;
    assert(!bender_dobytes(env, source, (int32_t)size, path, &fn));
    assert(bender_checktype(fn, BENDER_FUNCTION));
    bender_gcroot(fn);
    return fn;
}

#ifndef REPLAY_LINKED
static void emit_unit(BenderTable *env, Bender fn) {
    /* Like the desktop owner, pass the live function, not disassembly from AOT. */
    const char script[] =
        "(def module (dofile \"tools/jit-executor-unit.ben\"))\n"
        "(defn replay-unit [f]"
        "  (def r (((module 'emit) :value) 1 f))"
        "  (assert (r :ok) (string r))"
        "  (r :unit))\nreplay-unit";
    Bender emitter;
    assert(!bender_dostring(env, script, "<reduction-replay-emitter>", &emitter));
    assert(bender_checktype(emitter, BENDER_FUNCTION));
    BenderFiber *fiber = bender_fiber(bender_unwrap_function(emitter), 64, 1, &fn);
    assert(fiber);
    bender_gcroot(bender_wrap_fiber(fiber));
    fiber->env = env;
    BenderFiberStatus status = bender_loop_fiber(fiber);
    Bender out = fiber->last_value;
    if (status != BENDER_STATUS_DEAD) bender_stacktrace_ext(fiber, out, "emit");
    assert(status == BENDER_STATUS_DEAD);
    assert(bender_checktype(out, BENDER_STRING));
    BenderString text = bender_unwrap_string(out);
    size_t size = (size_t)bender_string_length(text);
    assert(size && size <= 256 * 1024);
    assert(fwrite(text, 1, size, stdout) == size && !fflush(stdout));
    bender_gcunroot(bender_wrap_fiber(fiber));
}

static const Unit *load_unit(const char *artifact) {
    void *handle = dlopen(artifact, RTLD_NOW | RTLD_LOCAL | RTLD_FIRST);
    if (!handle) fprintf(stderr, "%s\n", dlerror());
    assert(handle);
    /* Keep the loaded image alive until after VM teardown. */
    const Unit *(*getter)(void) = (const Unit *(*)(void))dlsym(handle, "desktop_jit_unit");
    assert(getter);
    const Unit *unit = getter();
    Dl_info getter_image, code_image;
    assert(unit && unit->code && unit->code->execute);
    assert(dladdr((const void *)getter, &getter_image) &&
           dladdr((const void *)unit->code->execute, &code_image) &&
           getter_image.dli_fbase == code_image.dli_fbase &&
           !strcmp(getter_image.dli_fname, artifact));
    return unit;
}
#else
extern const Unit *desktop_jit_unit(void);
#endif

static void warm(BenderFunction *fn) {
    const Bender args[] = {bender_wrap_integer(1), bender_wrap_integer(2), bender_wrap_number(0.25)};
    Bender result;
    assert(!fn->def->native_code);
    assert(BENDER_SIGNAL_OK == bender_pcall(fn, 3, args, &result, NULL));
    assert(bender_checktype(result, BENDER_NUMBER) && !fn->def->native_code);
}

static uint64_t bits(Bender value) {
#ifndef BENDER_NANBOX_64
#error Replay expects the desktop 64-bit Bender layout
#endif
    return value.u64;
}

static Slice run_slice(BenderFiber *fiber, const BenderFuncDef *def, int budget, int preset) {
    Slice s = {.pc = -1};
    if (preset) bender_interpreter_interrupt(NULL);
    bender_vm.quantum = budget != 0;
    bender_vm.quantum_inherit = budget;
    s.signal = bender_continue(fiber, bender_wrap_nil(), &s.out);
    s.remaining = bender_vm.quantum_remaining;
    assert(bits(s.out) == bits(fiber->last_value));
    if (s.signal == BENDER_SIGNAL_INTERRUPT) {
        const BenderStackFrame *frame = bender_fiber_frame(fiber);
        assert(frame->func->def == def);
        s.pc = (int32_t)(frame->pc - def->bytecode);
        assert(s.pc >= 0 && s.pc < def->bytecode_length);
        s.word = def->bytecode[s.pc];
        s.slots = (unsigned)def->slotcount;
        s.data = fiber->data + fiber->frame;
        s.resume_flags = fiber->flags & (BENDER_FIBER_RESUME_NO_SKIP | BENDER_FIBER_RESUME_NO_USEVAL);
        assert(s.resume_flags == (BENDER_FIBER_RESUME_NO_SKIP | BENDER_FIBER_RESUME_NO_USEVAL));
    } else {
        assert(s.signal == BENDER_SIGNAL_OK && !fiber->frame && bender_checktype(s.out, BENDER_NUMBER));
    }
    return s;
}

static void print_slice(const Slice *s) {
    printf("{\"signal\":%d,\"out\":\"%016" PRIx64 "\",\"pc\":%" PRId32
           ",\"word\":\"%08" PRIx32 "\",\"remaining\":%" PRId32 ",\"slots\":[",
           s->signal, bits(s->out), s->pc, s->word, s->remaining);
    for (unsigned i = 0; i < s->slots; ++i)
        printf("%s\"%016" PRIx64 "\"", i ? "," : "", bits(s->data[i]));
    printf("]}");
}

static void replay(BenderFunction *ref, BenderFunction *fn, const Unit *unit,
                   enum Kind kind, unsigned latch, const Case *test) {
    const Bender args[] = {bender_wrap_number(test->a), bender_wrap_number(test->b),
                          bender_wrap_number(test->z)};
    BenderFiber *left = bender_fiber(ref, 64, 3, args);
    assert(left);
    bender_gcroot(bender_wrap_fiber(left));
    BenderFiber *right = bender_fiber(fn, 64, 3, args);
    assert(right);
    bender_gcroot(bender_wrap_fiber(right));
    const unsigned trips = (unsigned)(test->b - test->a);
    /* The source compiler puts an add-immediate +1 to the counter right before the latch. */
    const uint32_t inc = fn->def->bytecode[latch - 1];
    assert((inc & 255) == JOP_ADD_IMMEDIATE && (inc >> 24) == 1);
    const unsigned counter = (inc >> 8) & 255;
    assert(counter < (unsigned)fn->def->slotcount);
    const uint64_t start_entries = unit->entries();
    const uint64_t start_divides = bender_native_exit_stat(JOP_DIVIDE);
    const uint64_t start_returns = bender_native_exit_stat(JOP_RETURN);
#ifdef REPLAY_LINKED
    const Witness start = replay_witness(latch);
    replay_arm(test->stimulus == LAST_CREDIT ? INJECT_LAST :
               test->stimulus == FULL_STRIP ? INJECT_FULL : INJECT_NONE);
#else
    assert(test->stimulus != LAST_CREDIT && test->stimulus != FULL_STRIP);
#endif
    int budget = test->budget;
    unsigned parks = 0, previous_retired = 0;
    for (unsigned round = 0; ; ++round) {
        assert(round <= trips + 2);
        const int injected = !round && (test->stimulus == LAST_CREDIT || test->stimulus == FULL_STRIP);
        const int preset = (!round && test->stimulus == PRESET) ||
                           (round == 1 && test->stimulus == PRESET_ON_RESUME);
        const int ref_budget = !round && test->stimulus == FULL_STRIP ? STRIP_WIDTH + 1 : budget;
        Slice expected = run_slice(left, ref->def, ref_budget, preset);
        if (preset) bender_interpreter_interrupt_handled(NULL);
        const uint64_t previous_entries = unit->entries(), previous_ops = unit->ops();
        Slice actual = run_slice(right, fn->def, budget, preset);
        if (preset || injected) bender_interpreter_interrupt_handled(NULL);
        const uint64_t divides = bender_native_exit_stat(JOP_DIVIDE) - start_divides;
        const uint64_t entries = unit->entries() - start_entries;
        unsigned progress = trips;
        if (actual.signal == BENDER_SIGNAL_INTERRUPT) {
            ++parks;
            assert(actual.pc == (int32_t)latch && expected.pc == actual.pc);
            assert(bender_checktype(actual.data[counter], BENDER_NUMBER));
            double done = bender_unwrap_number(actual.data[counter]) - test->a;
            assert(done >= 1 && done <= trips && done == (unsigned)done);
            progress = (unsigned)done;
        }
        printf("{\"case\":\"%s\",\"round\":%u,\"a\":%.0f,\"b\":%.0f,\"seed\":\"%016" PRIx64
               "\",\"budget\":%d,\"vm_budget\":%d,\"preset\":%d,"
               "\"injected\":%d,\"native_entries\":%" PRIu64 ",\"divide_exits\":%" PRIu64
               ",\"progress\":%u,\"parks\":%u,\"vm\":", test->name, round, test->a, test->b,
               bits(args[2]), budget, ref_budget, preset, injected, entries, divides, progress, parks);
        print_slice(&expected);
        printf(",\"native\":");
        print_slice(&actual);
#ifdef REPLAY_LINKED
        Witness w = replay_witness(latch);
        printf(",\"witness\":{\"batches\":%" PRIu64 ",\"credits\":%" PRIu64 ",\"full\":%" PRIu64
               ",\"last_polls\":%" PRIu64 ",\"rejects\":%" PRIu64 ",\"injections\":%" PRIu64
               ",\"retired_latches\":%" PRIu64 ",\"edges\":%" PRIu64 "}",
               w.batches - start.batches, w.credits - start.credits, w.full - start.full,
               w.last_polls - start.last_polls, w.rejects - start.rejects, w.injected - start.injected,
               w.retired_latches - start.retired_latches, w.edges - start.edges);
#endif
        puts("}");
        assert(!fflush(stdout));
        if (unit->entries() <= previous_entries || unit->ops() <= previous_ops) {
            fputs("reduction replay: no native work in enabled slice\n", stderr);
            exit(EXIT_FAILURE);
        }
        assert(!ref->def->native_code && fn->def->native_code == unit->code);
        assert(expected.signal == actual.signal && bits(expected.out) == bits(actual.out));
        assert(expected.pc == actual.pc && expected.word == actual.word &&
               expected.resume_flags == actual.resume_flags && expected.slots == actual.slots);
        assert(left->frame == right->frame && left->stacktop == right->stacktop);
        for (unsigned i = 0; i < expected.slots; ++i) assert(bits(expected.data[i]) == bits(actual.data[i]));
        const unsigned interrupt = actual.signal == BENDER_SIGNAL_INTERRUPT;
        const unsigned retired = progress - interrupt;
        assert(retired >= previous_retired);
        if (ref_budget)
            assert(ref_budget - expected.remaining == (int)(retired - previous_retired + (interrupt && !preset)));
        if (preset && round) assert(retired == previous_retired);
        previous_retired = retired;
        if (injected) {
            assert(expected.remaining == 0 && actual.signal == BENDER_SIGNAL_INTERRUPT);
            /* The original latch isn't retired or charged when auto_suspend is set. */
            assert(budget - actual.remaining == ref_budget - 1);
        } else {
            assert(expected.remaining == actual.remaining);
            if (actual.signal == BENDER_SIGNAL_INTERRUPT)
                assert(preset ? actual.remaining == budget : actual.remaining == 0);
        }
        if (preset) assert(actual.signal == BENDER_SIGNAL_INTERRUPT);
#ifdef REPLAY_LINKED
        const uint64_t strip_trips = w.credits - start.credits + w.last_polls - start.last_polls;
        /* Generic latches do not have a retire census; the strip's do. */
        assert(w.retired_latches - start.retired_latches == w.credits - start.credits);
        assert(w.edges - start.edges == retired + parks);
        if (kind == ARITHMETIC) {
            assert(w.batches == start.batches && !divides);
        } else {
            assert(strip_trips + divides == progress);
        }
        if (kind == CROSS_LIMIT && !round) {
            assert(w.full - start.full == 1 && strip_trips == STRIP_WIDTH);
            assert(divides == (unsigned)budget - STRIP_WIDTH);
        }
        if (injected && test->stimulus == FULL_STRIP) {
            assert(w.full - start.full == 1 && w.batches - start.batches == 1);
            assert(w.rejects - start.rejects == 1 && divides == 1 && progress == STRIP_WIDTH + 1);
        }
        if (injected && test->stimulus == LAST_CREDIT) {
            assert(w.credits - start.credits == (unsigned)budget - 1);
            assert(w.last_polls - start.last_polls == 1 && progress == (unsigned)budget);
        }
        if (injected) assert(w.injected - start.injected == 1);
#endif
        if (actual.signal == BENDER_SIGNAL_OK) {
            assert(divides == test->divides && bender_native_exit_stat(JOP_RETURN) - start_returns == 1);
            if (kind == CROSS_LIMIT) assert(bender_unwrap_number(actual.out) > 0x1p100);
            break;
        }
        if (budget == 1) budget = FORCE_BUDGET; /* otherwise the same latch is due forever */
    }
    bender_gcunroot(bender_wrap_fiber(right));
    bender_gcunroot(bender_wrap_fiber(left));
}

static void panel(BenderFunction *ref, BenderFunction *fn, const Unit *unit,
                  enum Kind kind, unsigned latch) {
    const Case common[] = {
        {"empty-neg-zero",      1,       1, -0.0,         129, QUANTUM,          0},
        {"one-pos-subnormal",   1,       2,  0x1p-1074,     1, QUANTUM,          0},
        {"one-neg-subnormal",   1,       2, -0x1p-1074,     1, QUANTUM,          0},
        {"narrow",              1,      14,  0.75,          2, QUANTUM,          0},
        {"sole-credit",         1,     140, -0.75,          1, QUANTUM,          0},
        {"width-minus-one",     1,     128,  0.25,        128, QUANTUM,          0},
        {"width",               1,     129, -0.75,        128, QUANTUM,          0},
        {"width-plus-one",      1,     130, -0.75,        129, QUANTUM,          0},
        {"multi",               1,     514,  0.25,        200, QUANTUM,          0},
        {"near-bound",     999744, 1000000, -0x1p-1074,   129, QUANTUM,          0},
        {"unmetered",           1,     259,  0.125,         0, QUANTUM,          0},
        {"preset-first",        1,      18, -0.75,          7, PRESET,           0},
        {"preset-retry",        1,      18,  0.75,          7, PRESET_ON_RESUME, 0},
    };
    const Case crossing[] = {
        {"cross-130",           1,     146,  0x1p100,    130, QUANTUM,         17},
        {"cross-200",           1,     264,  0x1p100,    200, QUANTUM,        135},
    };
    if (kind == CROSS_LIMIT) {
        for (size_t i = 0; i < sizeof crossing / sizeof *crossing; ++i)
            replay(ref, fn, unit, kind, latch, &crossing[i]);
    } else {
        for (size_t i = 0; i < sizeof common / sizeof *common; ++i) {
            Case c = common[i];
            if (kind == RECIPROCAL && c.stimulus == PRESET) c.divides = 1;
            replay(ref, fn, unit, kind, latch, &c);
        }
    }
    if (kind == RECIPROCAL) {
        const Case fallback = {"start-zero", 0, 135, -0.25, 129, QUANTUM, 135};
        replay(ref, fn, unit, kind, latch, &fallback);
#ifdef REPLAY_LINKED
        const Case last = {"inject-last-credit", 1, 19, 0.25, 7, LAST_CREDIT, 0};
        const Case full = {"inject-full-strip", 1, 514, -0.75, FORCE_BUDGET, FULL_STRIP, 1};
        replay(ref, fn, unit, kind, latch, &last);
        replay(ref, fn, unit, kind, latch, &full);
#endif
    }
}

int main(int argc, char **argv) {
    assert(argc == 3 || argc == 4);
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender target = load_fn(env, argv[2]);
    BenderFunction *fn = bender_unwrap_function(target);
    warm(fn);
#ifndef REPLAY_LINKED
    if (!strcmp(argv[1], "emit")) {
        assert(argc == 3);
        emit_unit(env, target);
        goto done;
    }
    const int negative = !strcmp(argv[1], "negative-control");
    assert(argc == 4 && (negative || !strcmp(argv[1], "dlopen")));
    const Unit *unit = load_unit(argv[3]);
#else
    assert(argc == 3 && !strcmp(argv[1], "linked"));
    const Unit *unit = desktop_jit_unit();
#endif
    /* The oracle is a separately compiled, unregistered definition. */
    Bender oracle = load_fn(env, argv[2]);
    BenderFunction *ref = bender_unwrap_function(oracle);
    assert(ref->def != fn->def && !ref->def->native_code);
    const uint32_t layout[] = DESKTOP_LAYOUT;
    const BenderNativeCode *code = unit ? unit->code : NULL;
    assert(unit && unit->version == 1 && unit->bytes == sizeof(Unit) &&
           !memcmp(unit->layout, layout, sizeof layout) && unit->matches == bender_native_matches &&
           unit->entries && unit->ops && !unit->entries() && !unit->ops() && code &&
           !code->known_capture_mask && bender_native_region_allowed(code, 0));
    assert(!bender_native_registry_count() && !fn->def->native_code);
    assert(bender_native_matches(ref->def, code) && bender_native_matches(fn->def, code));
    unsigned latch = 0;
    for (unsigned pc = 0; pc < (unsigned)code->length; ++pc)
        if ((code->words[pc] & 255) == JOP_JUMP && (int32_t)code->words[pc] < 0) {
            assert(!latch && pc && bender_native_region_allowed(code, pc));
            latch = pc;
        }
    assert(latch);
    /* Warm call is dead; no target replay fiber has been created yet. */
    assert(bender_native_register(fn, code) && fn->def->native_code == code);
#ifndef REPLAY_LINKED
    /* Deliberately suppress dispatch without changing the installed descriptor. */
    if (negative) bender_vm.native_possible = 0;
#endif
    const char *name = strrchr(argv[2], '/');
    name = name ? name + 1 : argv[2];
    enum Kind kind;
    if (!strcmp(name, "reciprocal.ben")) kind = RECIPROCAL;
    else if (!strcmp(name, "arithmetic.ben")) kind = ARITHMETIC;
    else {
        assert(!strcmp(name, "cross-limit.ben"));
        kind = CROSS_LIMIT;
    }
    panel(ref, fn, unit, kind, latch);
    assert(unit->entries() && !bender_native_registry_count());
    bender_gcunroot(oracle);
#ifndef REPLAY_LINKED
done:
#endif
    bender_gcunroot(target);
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
    return 0;
}

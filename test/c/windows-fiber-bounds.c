/* Win64 unwinders consult the thread's current stack interval, including
 * during a longjmp. Check it on real VM stacks and on return to the host.
 * AI-authored by OpenAI GPT-6.3 Astra. */
#define BENDER_API
#include "bender.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <setjmp.h>

typedef struct { uintptr_t low, high; } Bounds;
static Bounds shared;
static BenderFunction *nested;
static int visits;

static void check(int ok, const char *what) {
    if (!ok) {
        fprintf(stderr, "Win64 bounds: %s\n", what);
        exit(1);
    }
}

static Bounds current(void) {
    volatile NT_TIB *tib = (volatile NT_TIB *)NtCurrentTeb();
    Bounds result = {(uintptr_t)tib->StackLimit, (uintptr_t)tib->StackBase};
    volatile unsigned char marker = 0;
    check(result.low <= (uintptr_t)&marker && (uintptr_t)&marker < result.high, "live frame");
    return result;
}

static void restored(Bounds expected) {
    Bounds now = current();
    check(now.low == expected.low && now.high == expected.high, "restored stack");
}

static __declspec(noinline) void unwind(jmp_buf target) {
    longjmp(target, 1);
}

static Bender probe(int32_t argc, Bender *argv) {
    BenderFiber *f = bender_current_fiber();
    Bounds here = current();
    jmp_buf target;
    Bender value;
    (void)argc;
    if (f->shared_stack) {
        if (shared.high) restored(shared);
        shared = here;
    } else {
        uintptr_t base = (uintptr_t)f->native_stack_base;
        check(here.low == base && here.high == ((base + f->native_stack_size) & ~(uintptr_t)15),
              "private mapping");
    }
    if (!setjmp(target)) unwind(target);
    restored(here);
    ++visits;
    if (bender_truthy(argv[0])) {
        BenderFiber *child = bender_fiber(nested, 64, 0, NULL);
        bender_gcroot(bender_wrap_fiber(child));
        check(bender_continue(child, bender_wrap_nil(), &value) == BENDER_SIGNAL_OK, "nested return");
        restored(here);
        bender_gcunroot(bender_wrap_fiber(child));
        value = bender_fiber_yield(bender_wrap_integer(9));
        restored(here);
        return value;
    }
    return bender_wrap_integer(7);
}

static BenderFunction *compile_fn(BenderTable *env, const char *source) {
    Bender value;
    check(!bender_dostring(env, source, "win64-bounds", &value), "compile probe");
    bender_gcroot(value);
    return bender_unwrap_function(value);
}

static void exercise(BenderFunction *entry, int use_shared) {
    BenderFiber *f = bender_fiber(entry, 64, 0, NULL);
    bender_gcroot(bender_wrap_fiber(f));
    f->shared_stack = use_shared;
    for (int pass = 0; pass < 2; ++pass) {
        Bender value;
        Bounds host = current();
        if (pass) check(bender_fiber_reset(f, entry, 0, NULL) == f, "reset");
        check(bender_continue(f, bender_wrap_nil(), &value) == BENDER_SIGNAL_YIELD, "suspension");
        restored(host);
        check(bender_equals(value, bender_wrap_integer(9)), "yield value");
        check(bender_continue(f, bender_wrap_integer(7), &value) == BENDER_SIGNAL_OK, "completion");
        restored(host);
        check(bender_equals(value, bender_wrap_integer(7)), "return value");
    }
    bender_gcunroot(bender_wrap_fiber(f));
}

int main(void) {
    static const BenderReg functions[] = {{"check-bounds", probe, NULL}, {NULL, NULL, NULL}};
    bender_init();
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    bender_cfuns(env, NULL, functions);
    nested = compile_fn(env, "(fn [] (check-bounds false))");
    exercise(compile_fn(env, "(fn [] (check-bounds true))"), 0);
    exercise(compile_fn(env, "(fn [] (check-bounds false) (yield 9) (check-bounds false))"), 1);
    check(visits == 8 && shared.high, "all private and shared visits");
    bender_deinit();
    puts("Win64 stack bounds: nesting, unwind, suspension, reset and shared stacks passed");
    return 0;
}

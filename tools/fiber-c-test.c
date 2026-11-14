/* tools/fiber-c-test.c — Phase 1.1b proof (see docs/internals/native-fibers.md).
 *
 * Proves that real C call chains on a fiber's native stack survive
 * yield/resume via bender_fiber_yield: C locals intact across swaps,
 * resume values plumbed, rooted values surviving collections that run
 * while suspended, cancel unwinding through C frames, and clean marshal
 * refusal for C-frozen fibers.
 *
 * Build:  cc -O2 -Ibuild -Isrc/include tools/fiber-c-test.c \
 *             build/libbender.a -lm -lpthread -o /tmp/fiber-c-test
 * (or: make fibertest). Exit 0 on success, 1 on any failure. */

/* make fibertest compiles with the runtime's -std=c99 flags; ask glibc
 * for fork/pipe/waitpid/sysconf (Darwin and the BSDs expose them anyway). */
#if !defined(_WIN32) && !defined(_DEFAULT_SOURCE)
#define _DEFAULT_SOURCE
#endif

#include <bender.h>
/* state.h for bender_vm (committed-window reads in the D3 probes).
 * Needs -Isrc/core (see the fibertest Makefile line). */
#include "state.h"
#include "fiber.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifndef BENDER_WINDOWS
#include <unistd.h>
#include <sys/wait.h>
#endif
#ifdef BENDER_WINDOWS
#include <malloc.h>
#else
#include <alloca.h>
#endif

/* AddressSanitizer builds compile out the runtime's alternate signal
 * stack (fiber.c), so an over-cap death cannot print who killed it. */
#if defined(__SANITIZE_ADDRESS__)
#  define FIBER_TEST_ASAN 1
#elif defined(__has_feature)
#  if __has_feature(address_sanitizer)
#    define FIBER_TEST_ASAN 1
#  endif
#endif

static int failures = 0;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s\n", msg); failures++; } \
    else { printf("ok: %s\n", msg); } \
} while (0)

static int streq_cstring(Bender x, const char *s) {
    if (!bender_checktype(x, BENDER_STRING)) return 0;
    BenderString jstr = bender_unwrap_string(x);
    int32_t len = bender_string_length(jstr);
    return len == (int32_t) strlen(s) && !memcmp(jstr, s, (size_t) len);
}

/* Direct yield from C with C locals live across two suspensions. */
static Bender c_yield1(int32_t argc, Bender *argv) {
    bender_arity(argc, 1, 1);
    Bender tag = argv[0];
    int canary = 0x5A5A5A5A;
    int counter = 0;
    char tagbuf[32];
    snprintf(tagbuf, sizeof(tagbuf), "tag-ok");
    (void) tag;
    Bender r1 = bender_fiber_yield(bender_cstringv("first"));
    counter++;
    if (canary != 0x5A5A5A5A) bender_panic("canary clobbered after yield 1");
    Bender r2 = bender_fiber_yield(r1);
    counter++;
    if (canary != 0x5A5A5A5A) bender_panic("canary clobbered after yield 2");
    if (counter != 2) bender_panic("counter wrong");
    Bender tup[3];
    tup[0] = bender_cstringv(tagbuf);
    tup[1] = r2;
    tup[2] = bender_wrap_integer(counter);
    return bender_wrap_tuple(bender_tuple_n(tup, 3));
}

/* Three nested plain-C frames, innermost yields. */
static Bender c_inner(void) {
    int canary = 0xA5A5;
    const char *name = "inner";
    Bender r = bender_fiber_yield(bender_cstringv("deep"));
    if (canary != 0xA5A5) bender_panic("inner canary clobbered");
    if (strcmp(name, "inner") != 0) bender_panic("inner string local clobbered");
    return r;
}

static Bender c_mid(Bender x) {
    int canary = 0x1234;
    (void) x;
    Bender r = c_inner();
    if (canary != 0x1234) bender_panic("mid canary clobbered");
    Bender tup[2];
    tup[0] = r;
    tup[1] = bender_cstringv("mid");
    return bender_wrap_tuple(bender_tuple_n(tup, 2));
}

static Bender c_outer(int32_t argc, Bender *argv) {
    bender_arity(argc, 0, 0);
    (void) argv;
    int canary = 0x7777;
    Bender r = c_mid(bender_wrap_nil());
    if (canary != 0x7777) bender_panic("outer canary clobbered");
    Bender tup[2];
    tup[0] = r;
    tup[1] = bender_cstringv("outer");
    return bender_wrap_tuple(bender_tuple_n(tup, 2));
}

/* A table held via the shadow root stack (Phase 2b-i) across a
 * suspension + collection. No manual gcroot: the push/pop_to scope keeps
 * it alive, mirroring what generated code will emit around calls. */
static Bender c_rooted(int32_t argc, Bender *argv) {
    bender_arity(argc, 0, 0);
    (void) argv;
    size_t mark = bender_gcshadow_mark();
    BenderTable *t = bender_table(0);
    bender_table_put(t, bender_ckeywordv("k"), bender_cstringv("v-rooted"));
    bender_gcshadow_push(bender_wrap_table(t));
    Bender r = bender_fiber_yield(bender_wrap_table(t));
    /* A collection ran while suspended (see driver). The shadow-pinned
     * table and the C local pointing at it must still be valid. */
    Bender check = bender_table_get(t, bender_ckeywordv("k"));
    int ok = streq_cstring(check, "v-rooted");
    bender_gcshadow_pop_to(mark);
    if (!ok) bender_panic("rooted table did not survive suspension + collect");
    Bender tup[2];
    tup[0] = check;
    tup[1] = r;
    return bender_wrap_tuple(bender_tuple_n(tup, 2));
}

/* Deep C call chain holding one value per level on the shadow stack.
 * Each level pushes its table, recurses, verifies on the way out, and
 * pops exactly its own push -- the scoped discipline generated code
 * will follow. No manual gcroot anywhere on this path. */
static Bender c_deep_rec(int level, int *sump) {
    size_t mark = bender_gcshadow_mark();
    BenderTable *t = bender_table(0);
    bender_table_put(t, bender_ckeywordv("level"), bender_wrap_integer(level));
    bender_gcshadow_push(bender_wrap_table(t));
    Bender r;
    if (level == 0) {
        r = bender_fiber_yield(bender_cstringv("bottom"));
    } else {
        r = c_deep_rec(level - 1, sump);
    }
    Bender lv = bender_table_get(t, bender_ckeywordv("level"));
    if (!bender_checktype(lv, BENDER_NUMBER) || bender_unwrap_integer(lv) != level) {
        bender_panic("deep shadow table corrupted");
    }
    *sump += level;
    bender_gcshadow_pop_to(mark);
    return r;
}

static Bender c_deep(int32_t argc, Bender *argv) {
    bender_arity(argc, 1, 1);
    int depth = bender_unwrap_integer(argv[0]);
    int sum = 0;
    size_t entry = bender_gcshadow_mark();
    Bender r = c_deep_rec(depth, &sum);
    if (bender_gcshadow_mark() != entry) {
        bender_panic("shadow stack unbalanced across deep chain");
    }
    Bender tup[2];
    tup[0] = r;
    tup[1] = bender_wrap_integer(sum);
    return bender_wrap_tuple(bender_tuple_n(tup, 2));
}

static BenderFiber *run_fn(BenderTable *env, const char *name) {
    Bender v = bender_wrap_nil();
    if (bender_resolve(env, bender_csymbol(name), &v) == BENDER_BINDING_NONE) {
        printf("FAIL: cannot resolve %s\n", name);
        failures++;
        return NULL;
    }
    BenderFunction *fn = bender_unwrap_function(v);
    BenderFiber *f = bender_fiber(fn, 64, 0, NULL);
    f->env = env;
    bender_gcroot(bender_wrap_fiber(f));
    return f;
}

static BenderFiber *run_fn1(BenderTable *env, const char *name, Bender arg) {
    Bender v = bender_wrap_nil();
    if (bender_resolve(env, bender_csymbol(name), &v) == BENDER_BINDING_NONE) {
        printf("FAIL: cannot resolve %s\n", name);
        failures++;
        return NULL;
    }
    BenderFunction *fn = bender_unwrap_function(v);
    BenderFiber *f = bender_fiber(fn, 64, 1, &arg);
    f->env = env;
    bender_gcroot(bender_wrap_fiber(f));
    return f;
}

/* Phase D: grow-on-fault. Fat-frame C recursion to a calibrated depth:
 * depth 1500 x ~512B ≈ 750KB forces several growth faults on a 64KB
 * initial commit; the result proves transparent resume across growths.
 * alloca (not a volatile array: optimizers shrink those unpredictably)
 * pins the frame size; post-call work defeats tail calls. Over-cap
 * callers die identified (test 11, child process). */
static Bender c_grow_rec(int level, volatile char *touchp) {
    volatile char *pad = (volatile char *) alloca(448);
    pad[0] = (char) level;
    {
        int i;
        for (i = 1; i < 448; i++) pad[i] = (char) (pad[i - 1] + i);
    }
    *touchp += pad[0] + pad[447];
    Bender r;
    if (level == 0) {
        r = bender_wrap_integer(*touchp);
    } else {
        r = c_grow_rec(level - 1, touchp);
    }
    *touchp += pad[0];
    return r;
}

static Bender c_grow(int32_t argc, Bender *argv) {
    bender_arity(argc, 1, 1);
    int depth = bender_unwrap_integer(argv[0]);
    volatile char touch = 0;
    return c_grow_rec(depth, &touch);
}

/* Committed window below the mapping top, or 0 where untracked (flat). */
static size_t fiber_committed_window(BenderFiber *f) {
    if (NULL == f->native_stack_base || 0 == f->native_stack_size ||
            NULL == f->native_stack_committed)
        return 0;
    return (size_t) ((char *) f->native_stack_base + f->native_stack_size -
                     (char *) f->native_stack_committed);
}

/* Phase D3: self-calibrating red-zone touch. Recurse (alloca frames)
 * until the committed window reaches the usable start — i.e. a red
 * fault was handled and the overflow flag is armed — then unwind
 * without descending further. Returns [levels entered?]. Bounded by
 * maxlevel (never reached when growth works; keeps a broken handler
 * from hanging the suite). */
static Bender c_touch_red_rec(int level, int maxlevel, volatile char *touchp, int *entered) {
    volatile char *pad = (volatile char *) alloca(448);
    pad[0] = (char) level;
    {
        int i;
        for (i = 1; i < 448; i++) pad[i] = (char) (pad[i - 1] + i);
    }
    *touchp += pad[0] + pad[447];
    {
        BenderFiber *f = bender_vm.fiber;
        if (NULL != f && NULL != f->native_stack &&
                NULL != f->native_stack_committed &&
                f->native_stack_committed < f->native_stack) {
            *entered = 1;
            return bender_wrap_integer(level);
        }
    }
    Bender r;
    if (level >= maxlevel) {
        r = bender_wrap_integer(-1);
    } else {
        r = c_touch_red_rec(level + 1, maxlevel, touchp, entered);
    }
    *touchp += pad[0];
    return r;
}

static Bender c_touch_red(int32_t argc, Bender *argv) {
    (void) argc;
    (void) argv;
    volatile char touch = 0;
    int entered = 0;
    Bender r = c_touch_red_rec(0, 100000, &touch, &entered);
    Bender tup[2];
    tup[0] = bender_wrap_integer(entered);
    tup[1] = r;
    return bender_wrap_tuple(bender_tuple_n(tup, 2));
}

/* Running fiber's committed window and guard size: [window guard]. */
static Bender c_window(int32_t argc, Bender *argv) {
    (void) argc;
    (void) argv;
    BenderFiber *f = bender_vm.fiber;
    Bender tup[2];
    tup[0] = bender_wrap_integer((int32_t) fiber_committed_window(f));
    tup[1] = bender_wrap_integer((NULL == f->native_stack_base) ? -1 :
                                (int32_t) ((char *) f->native_stack - (char *) f->native_stack_base));
    return bender_wrap_tuple(bender_tuple_n(tup, 2));
}

static Bender c_noop(int32_t argc, Bender *argv) {
    (void) argc;
    (void) argv;
    return bender_wrap_nil();
}

#ifndef BENDER_WINDOWS
/* Is the byte at p readable? Ask the kernel (a pipe write copies it in and
 * fails with EFAULT when unmapped or PROT_NONE) instead of faulting. */
static int byte_readable(const void *p) {
    int fds[2];
    char drain;
    int ok;
    if (pipe(fds) != 0) return -1;
    ok = write(fds[1], p, 1) == 1;
    if (ok) (void) read(fds[0], &drain, 1);
    close(fds[0]);
    close(fds[1]);
    return ok;
}
#endif

int main(int argc, char **argv) {
    (void) argc;
    (void) argv;
    bender_init();
    BenderTable *env = bender_core_env(NULL);
    bender_def(env, "c-yield1", bender_wrap_cfunction(c_yield1), "(test helper)");
    bender_def(env, "c-outer", bender_wrap_cfunction(c_outer), "(test helper)");
    bender_def(env, "c-rooted", bender_wrap_cfunction(c_rooted), "(test helper)");
    bender_def(env, "c-deep", bender_wrap_cfunction(c_deep), "(test helper)");
    bender_def(env, "c-grow", bender_wrap_cfunction(c_grow), "(test helper)");
    bender_def(env, "c-touch-red", bender_wrap_cfunction(c_touch_red), "(test helper)");
    bender_def(env, "c-noop", bender_wrap_cfunction(c_noop), "(test helper)");
    bender_def(env, "c-window", bender_wrap_cfunction(c_window), "(test helper)");

    Bender out = bender_wrap_nil();
    if (bender_dostring(env,
            "(defn w1 [] (c-yield1 :ignored))"
            "(defn w2 [] (c-outer))"
            "(defn w3 [] (c-rooted))"
            "(defn w4 [d] (c-deep d))"
            "(defn w5 [d] (c-grow d))"
            "(defn w6 [] (c-touch-red) (c-noop))"
            "(defn w7 [] (c-window))",
            "fiber-c-test", &out)) {
        printf("FAIL: setup dostring failed\n");
        return 1;
    }

    /* 1. Direct C yield, two suspensions, C locals intact. */
    {
        BenderFiber *f = run_fn(env, "w1");
        Bender r = bender_wrap_nil();
        BenderSignal s = bender_continue(f, bender_wrap_nil(), &r);
        CHECK(s == BENDER_SIGNAL_YIELD && streq_cstring(r, "first"), "c yield 1 suspends");
        bender_collect(); /* collection while C-frozen must be safe */
        s = bender_continue(f, bender_cstringv("R1"), &r);
        CHECK(s == BENDER_SIGNAL_YIELD && streq_cstring(r, "R1"), "resume value echoes through C");
        s = bender_continue(f, bender_cstringv("R2"), &r);
        CHECK(s == BENDER_SIGNAL_OK, "c function completes");
        CHECK(bender_checktype(r, BENDER_TUPLE) &&
              streq_cstring(bender_unwrap_tuple(r)[0], "tag-ok") &&
              streq_cstring(bender_unwrap_tuple(r)[1], "R2") &&
              bender_unwrap_integer(bender_unwrap_tuple(r)[2]) == 2,
              "C locals intact across two swaps");
        CHECK(bender_fiber_status(f) == BENDER_STATUS_DEAD, "fiber dead");
        bender_gcunroot(bender_wrap_fiber(f));
    }

    /* 2. Three nested C frames frozen across one suspension. */
    {
        BenderFiber *f = run_fn(env, "w2");
        Bender r = bender_wrap_nil();
        BenderSignal s = bender_continue(f, bender_wrap_nil(), &r);
        CHECK(s == BENDER_SIGNAL_YIELD && streq_cstring(r, "deep"), "nested C chain suspends");
        s = bender_continue(f, bender_cstringv("RES"), &r);
        CHECK(s == BENDER_SIGNAL_OK, "nested C chain completes");
        Bender outer = bender_unwrap_tuple(r)[0];
        CHECK(streq_cstring(bender_unwrap_tuple(outer)[0], "RES") &&
              streq_cstring(bender_unwrap_tuple(outer)[1], "mid") &&
              streq_cstring(bender_unwrap_tuple(r)[1], "outer"),
              "resume value flows up all C frames, canaries held");
        bender_gcunroot(bender_wrap_fiber(f));
    }

    /* 3. Rooted value in a C local survives a collection mid-suspension. */
    {
        BenderFiber *f = run_fn(env, "w3");
        Bender r = bender_wrap_nil();
        BenderSignal s = bender_continue(f, bender_wrap_nil(), &r);
        CHECK(s == BENDER_SIGNAL_YIELD && bender_checktype(r, BENDER_TABLE), "rooted table yielded");
        bender_collect();
        bender_collect();
        s = bender_continue(f, bender_cstringv("back"), &r);
        CHECK(s == BENDER_SIGNAL_OK &&
              streq_cstring(bender_unwrap_tuple(r)[0], "v-rooted") &&
              streq_cstring(bender_unwrap_tuple(r)[1], "back"),
              "rooted C-local table intact after collects");
        bender_gcunroot(bender_wrap_fiber(f));
    }

    /* 4. Deep C chain on the shadow stack, no manual gcroot anywhere. */
    {
        BenderFiber *f = run_fn1(env, "w4", bender_wrap_integer(50));
        Bender r = bender_wrap_nil();
        BenderSignal s = bender_continue(f, bender_wrap_nil(), &r);
        CHECK(s == BENDER_SIGNAL_YIELD && streq_cstring(r, "bottom"), "deep chain suspends");
        bender_collect();
        bender_collect();
        bender_collect();
        s = bender_continue(f, bender_cstringv("UP"), &r);
        CHECK(s == BENDER_SIGNAL_OK, "deep chain completes");
        CHECK(bender_checktype(r, BENDER_TUPLE) &&
              streq_cstring(bender_unwrap_tuple(r)[0], "UP") &&
              bender_unwrap_integer(bender_unwrap_tuple(r)[1]) == 1275,
              "all 51 shadow-pinned tables intact (0+..+50=1275)");
        CHECK(bender_gcshadow_mark() == 0, "shadow stack balanced at host");
        bender_gcunroot(bender_wrap_fiber(f));
    }

    /* 5. Cancel unwinds through frozen C frames with the payload. */
    {
        BenderFiber *f = run_fn(env, "w1");
        Bender r = bender_wrap_nil();
        BenderSignal s = bender_continue(f, bender_wrap_nil(), &r);
        CHECK(s == BENDER_SIGNAL_YIELD, "suspended for cancel");
        s = bender_continue_signal(f, bender_cstringv("stop"), &r, BENDER_SIGNAL_ERROR);
        CHECK(s == BENDER_SIGNAL_ERROR && streq_cstring(r, "stop"), "cancel payload through C");
        CHECK(bender_fiber_status(f) == BENDER_STATUS_ERROR, "fiber error after cancel");
        bender_gcunroot(bender_wrap_fiber(f));
    }

    /* 6. Marshal of a C-frozen fiber is a clean error, not a crash. */
    {
        BenderFiber *f = run_fn(env, "w1");
        Bender r = bender_wrap_nil();
        BenderSignal s = bender_continue(f, bender_wrap_nil(), &r);
        CHECK(s == BENDER_SIGNAL_YIELD, "suspended for marshal");
        BenderTryState tstate;
        BenderSignal tsig = bender_try(&tstate);
        if (!tsig) {
            BenderBuffer *b = bender_buffer(10);
            bender_marshal(b, bender_wrap_fiber(f), NULL, 0);
            bender_restore(&tstate);
            CHECK(0, "marshal of C-frozen fiber must refuse");
        } else {
            const char *msg = (const char *) bender_unwrap_string(tstate.payload);
            bender_restore(&tstate);
            CHECK(strstr(msg, "c stackframe") != NULL, "marshal refuses C-frozen fiber cleanly");
        }
        /* Fiber still suspended and resumable afterwards. */
        s = bender_continue(f, bender_cstringv("R1"), &r);
        CHECK(s == BENDER_SIGNAL_YIELD && streq_cstring(r, "R1"), "fiber usable after refused marshal");
        bender_gcunroot(bender_wrap_fiber(f));
    }

    /* 8-11. Phase D grow-on-fault (POSIX grown stacks; flat builds
     * only check completion, never the window). */
    {
        BenderFiber *f = run_fn1(env, "w5", bender_wrap_integer(0));
        Bender r = bender_wrap_nil();
        BenderSignal s = bender_continue(f, bender_wrap_nil(), &r);
        CHECK(s == BENDER_SIGNAL_OK && bender_checktype(r, BENDER_NUMBER),
              "shallow C recursion completes");
#ifndef BENDER_WINDOWS
        /* With the warm stack cache on, a finished fiber hands its
         * (untouched-shape) mapping to the cache and is left unmapped. */
        CHECK(fiber_committed_window(f) == 64 * 1024 ||
              (bender_vm.stack_cache_on && NULL == f->native_stack_base &&
               bender_vm.stack_cache_count > 0),
              "idle fiber commits exactly the initial window (or retired it warm)");
#else
        CHECK(fiber_committed_window(f) == 0, "flat build tracks no window");
#endif
        bender_gcunroot(bender_wrap_fiber(f));
    }
    {
        BenderFiber *f = run_fn1(env, "w5", bender_wrap_integer(1500));
        Bender r = bender_wrap_nil();
        BenderSignal s = bender_continue(f, bender_wrap_nil(), &r);
        CHECK(s == BENDER_SIGNAL_OK && bender_checktype(r, BENDER_NUMBER),
              "750KB C recursion completes across growths");
#ifndef BENDER_WINDOWS
        {
            size_t w = fiber_committed_window(f);
            CHECK(w >= 512 * 1024 && w <= 2 * 1024 * 1024,
                  "committed window grew with use (and never past cap)");
        }
#endif
        CHECK(bender_fiber_status(f) == BENDER_STATUS_DEAD, "grown fiber dead");
        bender_gcunroot(bender_wrap_fiber(f));
    }
    {
        /* D5 accounting: 1000 idle fibers commit ~64MB total, not ~2GB.
         * Portable (no OS counters): the tracked window is the proof. */
        size_t total = 0;
        int i;
        for (i = 0; i < 1000; i++) {
            BenderFiber *f = run_fn1(env, "w5", bender_wrap_integer(0));
            total += fiber_committed_window(f);
            bender_gcunroot(bender_wrap_fiber(f));
        }
        bender_collect();
#ifndef BENDER_WINDOWS
        CHECK(total <= 1000 * 128 * 1024, "1k idle fibers commit small");
        printf("info: 1000 idle fibers commit %lu bytes total\n",
               (unsigned long) total);
#else
        (void) total;
        printf("info: flat build skips commit accounting\n");
#endif
    }
#ifndef BENDER_WINDOWS
    /* 11. Over-cap C recursion dies identified (child: fatal by design).
     * D3 catchable errors are the follow-up; slice 1 must at least name
     * the killer instead of corrupting into a mystery fault. */
    {
        int pipefd[2];
        CHECK(pipe(pipefd) == 0, "overflow pipe ready");
        pid_t pid = fork();
        if (pid == 0) {
            dup2(pipefd[1], STDERR_FILENO);
            close(pipefd[0]);
            close(pipefd[1]);
            {
                BenderFiber *f = run_fn1(env, "w5", bender_wrap_integer(20000));
                Bender r = bender_wrap_nil();
                (void) bender_continue(f, bender_wrap_nil(), &r);
            }
            _exit(0);
        }
        close(pipefd[1]);
        {
            char buf[256];
            size_t off = 0;
            ssize_t n;
            while ((n = read(pipefd[0], buf + off, sizeof(buf) - off - 1)) > 0) {
                off += (size_t) n;
                if (off >= sizeof(buf) - 1) break;
            }
            buf[off] = '\0';
            close(pipefd[0]);
            int status = 0;
            waitpid(pid, &status, 0);
            CHECK(WIFSIGNALED(status), "over-cap recursion dies by signal");
#ifdef FIBER_TEST_ASAN
            /* With no alternate stack, the fault on the exhausted stack
             * kills the child before any handler (ours or ASan's) can
             * print; only the death itself is checkable. */
            printf("info: ASan build: over-cap death message not checked "
                   "(no alternate signal stack; got %zu bytes)\n", off);
#else
            CHECK(strstr(buf, "fiber native stack overflow") != NULL,
                  "over-cap death names the stack");
#endif
        }
    }
#endif

    /* 12-14. Phase D3 catchable overflow: a red-zone touch arms the
     * flag; the next call surfaces it. Panics inside run_vm are caught
     * by the trampoline and delivered as ERROR returns (not host
     * longjmps), so assert on the return, not on bender_try. */
    {
        BenderFiber *f = run_fn(env, "w6");
        Bender r = bender_wrap_nil();
        BenderSignal s = bender_continue(f, bender_wrap_nil(), &r);
        CHECK(s == BENDER_SIGNAL_ERROR, "red touch raises on the next call");
        CHECK(bender_checktype(r, BENDER_STRING) &&
              strstr((const char *) bender_unwrap_string(r), "fiber native stack overflow") != NULL,
              "overflow raises catchably with its message");
        CHECK(bender_fiber_status(f) == BENDER_STATUS_ERROR, "overflowed fiber errors");
#ifndef BENDER_WINDOWS
        /* AI-authored hard-guard check: the red-zone touch committed the
         * red zone, yet the mapping's lowest page must stay PROT_NONE so
         * a stack that outruns the red zone faults instead of running
         * into a writable neighbor mapping (this was the once-in-twenty
         * "over-cap recursion dies by signal" flake). */
        if (NULL != f->native_stack_base && NULL != f->native_stack) {
            CHECK(f->native_stack_committed < f->native_stack,
                  "red zone committed by the touch");
            CHECK(byte_readable((char *) f->native_stack - 1) == 1,
                  "red zone is readable once committed");
            CHECK(byte_readable(f->native_stack_base) == 0,
                  "mapping base stays unreadable (hard guard)");
            CHECK((char *) f->native_stack_committed > (char *) f->native_stack_base,
                  "red zone never commits down to the mapping base");
        }
#endif
        bender_gcunroot(bender_wrap_fiber(f));
    }
    {
        /* Repeatability: fresh fibers catch again (red space remains). */
        int i;
        for (i = 0; i < 2; i++) {
            BenderFiber *f = run_fn(env, "w6");
            Bender r = bender_wrap_nil();
            BenderSignal s = bender_continue(f, bender_wrap_nil(), &r);
            CHECK(s == BENDER_SIGNAL_ERROR, "repeat overflow must raise");
            CHECK(bender_checktype(r, BENDER_STRING) &&
                  strstr((const char *) bender_unwrap_string(r), "fiber native stack overflow") != NULL,
                  "repeat overflow catchable");
            bender_gcunroot(bender_wrap_fiber(f));
        }
    }
    {
        /* Reset reclaim: an errored fiber reset for reuse leaves the
         * red zone (committed back out) with the flag clear. */
        Bender v = bender_wrap_nil();
        BenderFiber *f = NULL;
        if (bender_resolve(env, bender_csymbol("w6"), &v) == BENDER_BINDING_NONE) {
            CHECK(0, "cannot resolve w6 for reset test");
        } else {
            f = run_fn(env, "w6");
            Bender r = bender_wrap_nil();
            (void) bender_continue(f, bender_wrap_nil(), &r);
        }
        if (NULL != f) {
            CHECK(bender_fiber_status(f) == BENDER_STATUS_ERROR, "reset subject errored");
            f = bender_fiber_reset(f, bender_unwrap_function(v), 0, NULL);
            CHECK(!f->stack_overflowed, "reset clears the flag");
            CHECK(f->native_stack_committed == NULL ||
                    f->native_stack_committed >= f->native_stack,
                  "reset reclaims the red zone");
            bender_gcunroot(bender_wrap_fiber(f));
        }
    }

#ifndef BENDER_WINDOWS
    /* 15-22. AI-authored warm stack cache (fiber.c). A fiber that finished
     * normally retires an untouched-shape mapping to the per-VM cache; the
     * next first resume reuses it with the same guard and initial committed
     * window as a fresh mapping. Grown, overflowed and errored mappings are
     * never cached. With BENDER_FIBER_STACK_CACHE=0 nothing is retired. */
    {
        uint64_t retires0 = bender_vm.stack_cache_retires;
        BenderFiber *f = run_fn1(env, "w5", bender_wrap_integer(0));
        Bender r = bender_wrap_nil();
        BenderSignal s = bender_continue(f, bender_wrap_nil(), &r);
        CHECK(s == BENDER_SIGNAL_OK, "cache subject completes");
        if (bender_vm.stack_cache_on) {
            CHECK(NULL == f->native_stack_base && NULL == f->native_stack &&
                  0 == f->native_stack_size && NULL == f->native_stack_committed,
                  "finished fiber is left unmapped");
            CHECK(bender_vm.stack_cache_retires == retires0 + 1, "mapping retired once");
            CHECK(bender_vm.stack_cache_count >= 1 &&
                  bender_vm.stack_cache_count <= BENDER_FIBER_STACK_CACHE_MAX,
                  "cache holds the mapping within its bound");
        } else {
            CHECK(NULL != f->native_stack_base, "kill switch: finished fiber keeps its mapping");
            CHECK(bender_vm.stack_cache_retires == 0 && bender_vm.stack_cache_count == 0,
                  "kill switch: nothing retired");
        }
        /* Reset + resume of a retired fiber maps and primes afresh. */
        Bender v = bender_wrap_nil();
        bender_resolve(env, bender_csymbol("w7"), &v);
        f = bender_fiber_reset(f, bender_unwrap_function(v), 0, NULL);
        s = bender_continue(f, bender_wrap_nil(), &r);
        CHECK(s == BENDER_SIGNAL_OK && bender_checktype(r, BENDER_TUPLE),
              "reset fiber runs again after retiring its stack");
        bender_gcunroot(bender_wrap_fiber(f));
    }
    {
        /* A reused mapping is fresh-shaped: initial window, same guard. */
        uint64_t reuses0 = bender_vm.stack_cache_reuses;
        int had = bender_vm.stack_cache_count;
        BenderFiber *f = run_fn(env, "w7");
        Bender r = bender_wrap_nil();
        BenderSignal s = bender_continue(f, bender_wrap_nil(), &r);
        CHECK(s == BENDER_SIGNAL_OK && bender_checktype(r, BENDER_TUPLE), "window probe completes");
        if (s == BENDER_SIGNAL_OK && bender_checktype(r, BENDER_TUPLE)) {
            const Bender *t = bender_unwrap_tuple(r);
            long page = sysconf(_SC_PAGESIZE);
            CHECK(bender_unwrap_integer(t[0]) == 64 * 1024,
                  "running fiber sees exactly the initial committed window");
            CHECK(bender_unwrap_integer(t[1]) >= 64 * 1024 &&
                  bender_unwrap_integer(t[1]) % (page > 0 ? page : 4096) == 0,
                  "running fiber keeps a page-aligned guard below its stack");
        }
        if (bender_vm.stack_cache_on && had > 0) {
            CHECK(bender_vm.stack_cache_reuses == reuses0 + 1, "first resume reused a warm mapping");
        } else if (!bender_vm.stack_cache_on) {
            CHECK(bender_vm.stack_cache_reuses == 0, "kill switch: no reuse");
        }
        bender_gcunroot(bender_wrap_fiber(f));
    }
    {
        /* Grown mappings are not cached; the next fiber does not inherit
         * the grown window. */
        BenderFiber *g = run_fn1(env, "w5", bender_wrap_integer(1500));
        Bender r = bender_wrap_nil();
        BenderSignal s = bender_continue(g, bender_wrap_nil(), &r);
        CHECK(s == BENDER_SIGNAL_OK, "grown subject completes");
        CHECK(NULL != g->native_stack_base && fiber_committed_window(g) > 64 * 1024,
              "grown mapping stays with its fiber");
        BenderFiber *f = run_fn(env, "w7");
        s = bender_continue(f, bender_wrap_nil(), &r);
        CHECK(s == BENDER_SIGNAL_OK && bender_checktype(r, BENDER_TUPLE) &&
              bender_unwrap_integer(bender_unwrap_tuple(r)[0]) == 64 * 1024,
              "fiber after a grown one starts with the initial window");
        bender_gcunroot(bender_wrap_fiber(f));
        bender_gcunroot(bender_wrap_fiber(g));
    }
    {
        /* Red-zone overflow on a reused mapping is still caught, and the
         * overflowed mapping is never handed on. */
        int i;
        for (i = 0; i < 3; i++) {
            uint64_t reuses0 = bender_vm.stack_cache_reuses;
            int had = bender_vm.stack_cache_count;
            BenderFiber *f = run_fn(env, "w6");
            Bender r = bender_wrap_nil();
            BenderSignal s = bender_continue(f, bender_wrap_nil(), &r);
            CHECK(s == BENDER_SIGNAL_ERROR && bender_checktype(r, BENDER_STRING) &&
                  strstr((const char *) bender_unwrap_string(r), "fiber native stack overflow") != NULL,
                  "overflow on a (possibly reused) mapping raises catchably");
            if (bender_vm.stack_cache_on && had > 0) {
                CHECK(bender_vm.stack_cache_reuses == reuses0 + 1, "overflow subject ran on a warm mapping");
            }
            CHECK(NULL != f->native_stack_base, "errored fiber keeps its mapping");
            bender_gcunroot(bender_wrap_fiber(f));
            /* Refill the cache for the next round with a clean finisher. */
            BenderFiber *c = run_fn1(env, "w5", bender_wrap_integer(0));
            (void) bender_continue(c, bender_wrap_nil(), &r);
            bender_gcunroot(bender_wrap_fiber(c));
        }
    }
    {
        /* Bounded: many finishers never hold more than the cap. */
        int i;
        BenderFiber *fs[BENDER_FIBER_STACK_CACHE_MAX + 3];
        Bender r = bender_wrap_nil();
        for (i = 0; i < BENDER_FIBER_STACK_CACHE_MAX + 3; i++) {
            fs[i] = run_fn1(env, "w5", bender_wrap_integer(0));
        }
        /* Map them all first (resume each to a yield-free completion one
         * at a time would just recycle one mapping). */
        for (i = 0; i < BENDER_FIBER_STACK_CACHE_MAX + 3; i++) {
            bender_fiber_ensure_native_stack(fs[i]);
        }
        for (i = 0; i < BENDER_FIBER_STACK_CACHE_MAX + 3; i++) {
            (void) bender_continue(fs[i], bender_wrap_nil(), &r);
        }
        CHECK(bender_vm.stack_cache_count <= BENDER_FIBER_STACK_CACHE_MAX,
              "warm cache never exceeds its bound");
        for (i = 0; i < BENDER_FIBER_STACK_CACHE_MAX + 3; i++) {
            bender_gcunroot(bender_wrap_fiber(fs[i]));
        }
        bender_collect();
    }
    {
        /* Overflow, then reuse the SAME fiber through bender_pcall (reset)
         * and finish OK. The red-zone entry left the whole usable window
         * read-write; reset must record that, so the shape check refuses
         * to retire the now fully committed, dirty mapping. */
        Bender v5 = bender_wrap_nil();
        bender_resolve(env, bender_csymbol("w5"), &v5);
        BenderFiber *f = run_fn(env, "w6");
        Bender r = bender_wrap_nil();
        BenderSignal s = bender_continue(f, bender_wrap_nil(), &r);
        CHECK(s == BENDER_SIGNAL_ERROR, "reuse subject overflows");
        uint64_t retires0 = bender_vm.stack_cache_retires;
        void *base0 = f->native_stack_base;
        Bender zero = bender_wrap_integer(0);
        BenderFiber *pf = f;
        s = bender_pcall(bender_unwrap_function(v5), 1, &zero, &r, &pf);
        CHECK(pf == f, "pcall reused the overflowed fiber");
        CHECK(s == BENDER_SIGNAL_OK, "reset-after-overflow fiber finishes OK");
        CHECK(f->native_stack_base == base0 && NULL != base0,
              "reset-after-overflow mapping stays with its fiber");
        CHECK(NULL != f->native_stack && f->native_stack_committed == f->native_stack,
              "reset records the whole usable window as committed");
        CHECK(bender_vm.stack_cache_retires == retires0,
              "reset-after-overflow mapping is not retired");
        bender_gcunroot(bender_wrap_fiber(f));
    }
    {
        /* Fibers parked with live C frames (swap-suspended) keep their
         * mappings while many other fibers retire and reuse stacks; on
         * resume every C local is intact. A cache that handed out a live
         * mapping would clobber the canaries or the parked frames. */
        Bender r = bender_wrap_nil();
        BenderFiber *p1 = run_fn(env, "w1");
        BenderSignal s1 = bender_continue(p1, bender_wrap_nil(), &r);
        CHECK(s1 == BENDER_SIGNAL_YIELD && streq_cstring(r, "first"), "p1 parks with live C frames");
        BenderFiber *p2 = run_fn(env, "w2");
        BenderSignal s2 = bender_continue(p2, bender_wrap_nil(), &r);
        CHECK(s2 == BENDER_SIGNAL_YIELD && streq_cstring(r, "deep"), "p2 parks with three C frames");
        void *b1 = p1->native_stack_base;
        void *b2 = p2->native_stack_base;
        CHECK(NULL != b1 && NULL != b2 && b1 != b2, "parked fibers hold distinct private mappings");
        uint64_t reuses0 = bender_vm.stack_cache_reuses;
        int clash = 0;
        int i;
        for (i = 0; i < 300; i++) {
            BenderFiber *f = run_fn1(env, "w5", bender_wrap_integer((i % 25 == 0) ? 600 : 0));
            bender_fiber_ensure_native_stack(f);
            if (f->native_stack_base == b1 || f->native_stack_base == b2) clash = 1;
            (void) bender_continue(f, bender_wrap_nil(), &r);
            {
                int k;
                for (k = 0; k < bender_vm.stack_cache_count; k++) {
                    if (bender_vm.stack_cache_base[k] == b1 ||
                            bender_vm.stack_cache_base[k] == b2) clash = 1;
                }
            }
            bender_gcunroot(bender_wrap_fiber(f));
            if (i % 50 == 0) bender_collect();
        }
        CHECK(!clash, "no live parked mapping is ever cached or handed out");
        if (bender_vm.stack_cache_on) {
            CHECK(bender_vm.stack_cache_reuses >= reuses0 + 250, "churn really reused warm mappings");
        }
        CHECK(p1->native_stack_base == b1 && p2->native_stack_base == b2,
              "parked fibers still own their mappings");
        s1 = bender_continue(p1, bender_cstringv("R1"), &r);
        CHECK(s1 == BENDER_SIGNAL_YIELD && streq_cstring(r, "R1"), "p1 resumes through its C frames");
        s1 = bender_continue(p1, bender_cstringv("R2"), &r);
        CHECK(s1 == BENDER_SIGNAL_OK &&
              streq_cstring(bender_unwrap_tuple(r)[0], "tag-ok") &&
              streq_cstring(bender_unwrap_tuple(r)[1], "R2") &&
              bender_unwrap_integer(bender_unwrap_tuple(r)[2]) == 2,
              "p1 C locals intact after cache churn");
        s2 = bender_continue(p2, bender_cstringv("RES"), &r);
        CHECK(s2 == BENDER_SIGNAL_OK &&
              streq_cstring(bender_unwrap_tuple(bender_unwrap_tuple(r)[0])[0], "RES") &&
              streq_cstring(bender_unwrap_tuple(bender_unwrap_tuple(r)[0])[1], "mid") &&
              streq_cstring(bender_unwrap_tuple(r)[1], "outer"),
              "p2 nested C canaries intact after cache churn");
        bender_gcunroot(bender_wrap_fiber(p1));
        bender_gcunroot(bender_wrap_fiber(p2));
    }
#endif

    /* 7. Yield with no current fiber panics instead of crashing. */
    {
        BenderTryState tstate;
        BenderSignal tsig = bender_try(&tstate);
        if (!tsig) {
            bender_fiber_yield(bender_wrap_nil());
            bender_restore(&tstate);
            CHECK(0, "yield with no fiber must panic");
        } else {
            const char *msg = (const char *) bender_unwrap_string(tstate.payload);
            bender_restore(&tstate);
            CHECK(msg != NULL && strstr(msg, "no current fiber") != NULL,
                  "yield with no fiber panics cleanly");
        }
    }

    bender_deinit();
    if (failures) {
        printf("fiber-c-test: %d FAILURES\n", failures);
        return 1;
    }
    printf("fiber-c-test: all passed\n");
    return 0;
}

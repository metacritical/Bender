/* AI-authored regression for VM-wide collection exclusion. Compile against
 * matching state.h and build/libbender.a. Modes: ordinary, registry, mark,
 * fiber, process, ev, resume, panic-finalizer, panic-mark. */
#include <bender.h>
#include "state.h"
#include "gc.h"
#include "proc.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int calls, nested, enabled, panic_mode, catch_mode;
static BenderFiber *scope, *resumer;
static BenderProcess *process;
static int request(void *p, size_t n) {
    (void) p; (void) n;
    if (!enabled) return 0;
    calls++;
    if (catch_mode) {
        BenderTryState ts;
        BenderSignal sig = bender_try(&ts);
        if (sig == BENDER_SIGNAL_OK) bender_panic("caught collection callback panic");
        bender_restore(&ts);
        assert(sig == BENDER_SIGNAL_ERROR);
    }
    if (panic_mode) bender_panic("test collection callback panic");
    if (!nested) {
        nested = 1;
        uint64_t cycle = bender_vm.gc_visit_cycle;
        bender_collect();
        assert(bender_vm.gc_visit_cycle == cycle && "recursive major");
        bender_collect_minor();
        assert(bender_vm.gc_visit_cycle == cycle && "recursive minor");
        if (scope) {
            bender_collect_fiber_minor(scope);
            assert(bender_vm.gc_visit_cycle == cycle && "recursive fiber minor");
            bender_collect_process(process);
            assert(bender_vm.gc_visit_cycle == cycle && "recursive process minor");
        }
        if (resumer) {
            Bender out;
            assert(BENDER_SIGNAL_OK == bender_continue(resumer, bender_wrap_nil(), &out));
            assert(bender_vm.gc_visit_cycle == cycle && "fiber switch bypassed guard");
        }
        nested = 0;
    }
    return 0;
}
static int mark(void *p, size_t n) { return request(p, n); }
static void evmark(BenderFiber *f, BenderAsyncEvent event) {
    (void) f;
    if (event == BENDER_ASYNC_EVENT_MARK) request(NULL, 0);
}
static const BenderAbstractType ordinary = {
    .name = "test/reentrant-finalizer", .gc = request
};
static const BenderAbstractType threaded = {
    .name = "test/reentrant-perthread", .gcperthread = request
};
static const BenderAbstractType marked = {
    .name = "test/reentrant-mark", .gcmark = mark
};
static void fixture(BenderFunction *fn) {
    scope = bender_fiber(fn, 16, 0, NULL);
    bender_gcroot(bender_wrap_fiber(scope));
    process = bender_abstract(&bender_proc_type, sizeof(BenderProcess));
    memset(process, 0, sizeof(*process));
    process->exit_reason = bender_wrap_nil();
    process->fiber = scope;
    process->isolated_heap = 1;
    bender_gcroot(bender_wrap_abstract(process));
    scope->proc = process;
    scope->env = bender_table(4);
    bender_table_put(scope->env, bender_wrap_integer(0),
                     bender_wrap_abstract(bender_abstract(&marked, 0)));
    BenderFiber *saved = bender_vm.gc_alloc_ctx;
    bender_vm.gc_alloc_ctx = scope;
    for (int i = 0; i < 4096; i++) bender_array(8);
    bender_vm.gc_alloc_ctx = saved;
}
int main(int argc, char **argv) {
    assert(!bender_init());
    const char *mode = argc > 1 ? argv[1] : "ordinary";
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender fn;
    assert(!bender_dostring(env, "(fn [] (gccollect))", "reentrant", &fn));
    bender_gcroot(fn);
    panic_mode = !strncmp(mode, "panic-", 6);
    catch_mode = !strcmp(mode, "caught");
    int scoped = !strcmp(mode, "fiber") || !strcmp(mode, "process") || !strcmp(mode, "ev");
    if (scoped) fixture(bender_unwrap_function(fn));
    if (!strcmp(mode, "resume")) {
        resumer = bender_fiber(bender_unwrap_function(fn), 16, 0, NULL);
        bender_gcroot(bender_wrap_fiber(resumer));
    }
    enabled = 1;
    if (!strcmp(mode, "registry")) {
        void *p = bender_abstract_threaded(&threaded, 0);
        bender_abstract_incref(p);
        bender_collect();
        assert(calls == 1);
        bender_abstract_decref(p);
    } else if (scoped) {
        if (!strcmp(mode, "ev")) scope->ev_callback = evmark;
        uint64_t cycle = bender_vm.gc_visit_cycle;
        if (!strcmp(mode, "process")) bender_collect_process(process);
        else {
            bender_collect_fiber_minor(scope);
            assert(bender_fiber_minor_last_kind == 2 && "must perform genuine scoped collection");
        }
        assert(bender_vm.gc_visit_cycle != cycle);
        assert(calls > 0);
        scope->ev_callback = NULL;
    } else if (!strcmp(mode, "mark") || !strcmp(mode, "panic-mark")) {
        Bender v = bender_wrap_abstract(bender_abstract(&marked, 0));
        bender_gcroot(v);
        bender_collect();
        assert(calls > 0);
        bender_gcunroot(v);
    } else {
        bender_abstract(&ordinary, 0);
        bender_collect();
        assert(calls == 1);
    }
    enabled = 0;
    if (scope) scope->proc = NULL;
    uint64_t cycle = bender_vm.gc_visit_cycle;
    bender_collect();
    assert(bender_vm.gc_visit_cycle != cycle);
    assert(!bender_vm.gc_suspend && !bender_vm.gc_active);
    bender_deinit();
    puts("PASS: callback collection suppressed; subsequent collection runs");
    return 0;
}

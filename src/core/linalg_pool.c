/* AI-authored: linalg's persistent worker pool (docs/internals/linalg-design.md,
 * "Multi-core CPU").
 *
 * (linalg/parallel entry tasks) runs one call of the core function named
 * `entry` per task, each on a pool worker, and returns when all are done.
 * A task is a tuple of numbers and f64/f32 tvecs. Every worker owns a Bender
 * VM of its own (bender_init + the core image), created on first use and kept
 * for the life of the process; a worker never touches the caller's heap. A
 * tvec argument reaches the worker as a borrowed view of the caller's storage
 * (bender_tvec_borrow: no block, so the worker's GC never frees it), which the
 * worker detaches (length 0) before it reports the task done. The calling
 * fiber stays inside this one C call until every task has finished, so its
 * storage cannot move or die and its GC cannot run meanwhile; linalg only
 * hands workers disjoint output ranges, so no two threads write one element
 * and the results do not depend on the thread count.
 *
 * Threads go through the runtime's portable layer: pthreads on POSIX, Win32
 * threads, critical sections and condition variables on Windows. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "util.h"
#include "state.h"
#include "tvec.h"
#include "linalg_rt.h"
#endif
#include <stdio.h>
#include <string.h>

#ifndef BENDER_SINGLE_THREADED
#ifdef BENDER_WINDOWS
#include <windows.h>
#else
#include <pthread.h>
#endif
#endif

#define LINALG_POOL_MAX 64
#define LINALG_ARG_MAX 32
#define LINALG_TASK_MAX 1024

typedef struct {
    int kind;           /* 0 number, 1 f64 tvec, 2 f32 tvec */
    double number;
    void *data;
    int64_t length;
    int foreign_nan;
} LinalgArg;

typedef struct {
    char entry[96];
    int32_t argc;
    LinalgArg args[LINALG_ARG_MAX];
    int done;
    char error[256];
} LinalgTask;

#ifndef BENDER_SINGLE_THREADED
typedef struct {
#ifdef BENDER_WINDOWS
    CRITICAL_SECTION lock, call;
    CONDITION_VARIABLE wake, idle;
#else
    pthread_mutex_t lock, call;
    pthread_cond_t wake, idle;
#endif
    int workers;          /* threads started */
    LinalgTask *tasks;    /* current batch (caller's C stack) */
    int32_t ntasks, next, pending, active, limit;
} LinalgPool;

static LinalgPool linalg_pool;
static int linalg_pool_ok;
static BENDER_THREAD_LOCAL int linalg_pool_in_worker;
static void linalg_lock(void) {
#ifdef BENDER_WINDOWS
    EnterCriticalSection(&linalg_pool.lock);
#else
    pthread_mutex_lock(&linalg_pool.lock);
#endif
}
static void linalg_unlock(void) {
#ifdef BENDER_WINDOWS
    LeaveCriticalSection(&linalg_pool.lock);
#else
    pthread_mutex_unlock(&linalg_pool.lock);
#endif
}
static void linalg_wait(int idle) {
#ifdef BENDER_WINDOWS
    SleepConditionVariableCS(idle ? &linalg_pool.idle : &linalg_pool.wake, &linalg_pool.lock, INFINITE);
#else
    pthread_cond_wait(idle ? &linalg_pool.idle : &linalg_pool.wake, &linalg_pool.lock);
#endif
}
static void linalg_signal(int idle) {
#ifdef BENDER_WINDOWS
    if (idle) WakeAllConditionVariable(&linalg_pool.idle);
    else WakeAllConditionVariable(&linalg_pool.wake);
#else
    if (idle) pthread_cond_broadcast(&linalg_pool.idle);
    else pthread_cond_broadcast(&linalg_pool.wake);
#endif
}

/* Run one task on this worker's VM. */
static void linalg_run_task(LinalgTask *t) {
    Bender fnv = bender_wrap_nil();
    BenderTable *env = bender_vm.core_env;
    if (!env || bender_resolve(env, bender_csymbol(t->entry), &fnv) == BENDER_BINDING_NONE ||
            !bender_checktype(fnv, BENDER_FUNCTION)) {
        snprintf(t->error, sizeof(t->error), "linalg/parallel: no core function %s", t->entry);
        return;
    }
    BenderArray *argv = bender_array(t->argc);
    bender_gcroot(bender_wrap_array(argv));
    for (int32_t i = 0; i < t->argc; i++) {
        LinalgArg *a = t->args + i;
        Bender v = a->kind == 0 ? bender_wrap_number(a->number)
                   : bender_tvec_borrow(a->data, a->length, a->kind == 1 ? 1 : 0, a->foreign_nan);
        bender_array_push(argv, v);
    }
    Bender out;
    BenderSignal sig = bender_pcall(bender_unwrap_function(fnv), t->argc, argv->data, &out, NULL);
    if (sig != BENDER_SIGNAL_OK) {
        const uint8_t *msg = bender_checktype(out, BENDER_STRING) ? bender_unwrap_string(out) : NULL;
        snprintf(t->error, sizeof(t->error), "linalg/parallel: %s failed: %s", t->entry,
                 msg ? (const char *) msg : "error");
    }
    for (int32_t i = 0; i < argv->count; i++)
        if (t->args[i].kind != 0) bender_tvec_unborrow(argv->data[i]);
    bender_gcunroot(bender_wrap_array(argv));
}

#ifdef BENDER_WINDOWS
static DWORD WINAPI linalg_worker(LPVOID arg) {
#else
static void *linalg_worker(void *arg) {
#endif
    (void) arg;
    bender_init();
    bender_core_env(NULL);
    /* A private compute VM: no other task to preempt for. */
    bender_vm.quantum = 0;
    linalg_pool_in_worker = 1;
    linalg_lock();
    for (;;) {
        while (linalg_pool.next >= linalg_pool.ntasks || linalg_pool.active >= linalg_pool.limit)
            linalg_wait(0);
        LinalgTask *t = linalg_pool.tasks + linalg_pool.next++;
        linalg_pool.active++;
        linalg_unlock();
        linalg_run_task(t);
        linalg_lock();
        linalg_pool.active--;
        if (--linalg_pool.pending == 0) linalg_signal(1);
        else linalg_signal(0);
    }
#ifdef BENDER_WINDOWS
    return 0;
#else
    return NULL;
#endif
}

static int linalg_pool_cores(void) { return bender_linalg_perf_cores(); }

#ifdef BENDER_WINDOWS
static BOOL CALLBACK linalg_pool_init(PINIT_ONCE once, PVOID p, PVOID *ctx) {
    (void) once; (void) p; (void) ctx;
#else
static pthread_once_t linalg_pool_once = PTHREAD_ONCE_INIT;
/* A forked child (os/posix-fork) inherits the pool's state but none of its
 * threads (and possibly a lock another thread held at the fork): it must
 * never wait for a worker, so it runs every task itself (same results). */
static void linalg_pool_atfork_child(void) { linalg_pool_ok = 0; }
static void linalg_pool_init(void) {
    if (pthread_atfork(NULL, NULL, linalg_pool_atfork_child)) return;
#endif
    int n = linalg_pool_cores();
    if (n > LINALG_POOL_MAX) n = LINALG_POOL_MAX;
#ifdef BENDER_WINDOWS
    InitializeCriticalSection(&linalg_pool.lock);
    InitializeCriticalSection(&linalg_pool.call);
    InitializeConditionVariable(&linalg_pool.wake);
    InitializeConditionVariable(&linalg_pool.idle);
    for (int i = 0; i < n; i++) {
        HANDLE h = CreateThread(NULL, (SIZE_T) 8 << 20, linalg_worker, NULL, 0, NULL);
        if (!h) break;
        CloseHandle(h);
        linalg_pool.workers++;
    }
#else
    pthread_mutex_init(&linalg_pool.lock, NULL);
    pthread_mutex_init(&linalg_pool.call, NULL);
    pthread_cond_init(&linalg_pool.wake, NULL);
    pthread_cond_init(&linalg_pool.idle, NULL);
    for (int i = 0; i < n; i++) {
        pthread_t th;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, (size_t) 8 << 20);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
        int err = pthread_create(&th, &attr, linalg_worker, NULL);
        pthread_attr_destroy(&attr);
        if (err) break;
        linalg_pool.workers++;
    }
#endif
    linalg_pool_ok = linalg_pool.workers > 0;
#ifdef BENDER_WINDOWS
    return TRUE;
#endif
}

/* Run tasks[0..n) on up to `limit` workers; 0 when the pool is unavailable
 * or busy with another VM's call (the caller then runs single-threaded). */
static int linalg_pool_run(LinalgTask *tasks, int32_t n, int32_t limit) {
    if (linalg_pool_in_worker) return 0;
#ifdef BENDER_WINDOWS
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
    InitOnceExecuteOnce(&once, linalg_pool_init, NULL, NULL);
    if (!linalg_pool_ok) return 0;
    if (!TryEnterCriticalSection(&linalg_pool.call)) return 0;
#else
    pthread_once(&linalg_pool_once, linalg_pool_init);
    if (!linalg_pool_ok) return 0;
    if (pthread_mutex_trylock(&linalg_pool.call)) return 0;
#endif
    linalg_lock();
    linalg_pool.tasks = tasks;
    linalg_pool.next = 0;
    linalg_pool.pending = n;
    linalg_pool.limit = limit;
    linalg_pool.ntasks = n;
    linalg_signal(0);
    while (linalg_pool.pending > 0) linalg_wait(1);
    linalg_pool.ntasks = 0;
    linalg_pool.next = 0;
    linalg_pool.tasks = NULL;
    linalg_unlock();
#ifdef BENDER_WINDOWS
    LeaveCriticalSection(&linalg_pool.call);
#else
    pthread_mutex_unlock(&linalg_pool.call);
#endif
    return 1;
}
#else
static int linalg_pool_run(LinalgTask *tasks, int32_t n, int32_t limit) {
    /* Worker VMs require thread-local runtime state. Use the caller's fallback. */
    (void) tasks;
    (void) n;
    (void) limit;
    return 0;
}
#endif

BENDER_CORE_FN(cfun_linalg_parallel,
               "(linalg/parallel entry tasks threads)",
               "Internal: run (entry ;task) for every task tuple of numbers and "
               "f64/f32 tvecs on up to `threads` pool workers, each with its own "
               "VM; returns true when done, false when the pool is unavailable "
               "or busy (the caller then runs the tasks itself). Callers must "
               "give tasks disjoint output ranges.") {
    bender_fixarity(argc, 3);
    const uint8_t *entry = bender_getsymbol(argv, 0);
    BenderView tv = bender_getindexed(argv, 1);
    int32_t limit = bender_getinteger(argv, 2);
    if (tv.len <= 0) return bender_wrap_true();
    if (tv.len > LINALG_TASK_MAX) bender_panic("linalg/parallel: too many tasks");
    if (strlen((const char *) entry) >= sizeof(((LinalgTask *) 0)->entry))
        bender_panic("linalg/parallel: entry name too long");
    {
        /* Only the linalg worker task entry points may run on pool threads. */
        static const char *const allowed[] = {"linalg/gemm-task", "linalg/ew-task", "linalg/sum-task", "linalg/bprog-task"};
        int ok = 0;
        for (size_t k = 0; k < sizeof(allowed) / sizeof(allowed[0]); k++)
            if (strcmp((const char *) entry, allowed[k]) == 0) ok = 1;
        if (!ok) bender_panic("linalg/parallel: not a linalg task entry point");
    }
    if (limit < 1) limit = 1;
    LinalgTask *tasks = bender_smalloc((size_t) tv.len * sizeof(LinalgTask));
    memset(tasks, 0, (size_t) tv.len * sizeof(LinalgTask));
    for (int32_t i = 0; i < tv.len; i++) {
        LinalgTask *t = tasks + i;
        BenderView av;
        av.items = NULL; av.len = 0;
        if (!bender_indexed_view(tv.items[i], &av.items, &av.len) || av.len > LINALG_ARG_MAX) {
            bender_sfree(tasks);
            bender_panic("linalg/parallel: each task is a tuple of at most 32 arguments");
        }
        memcpy(t->entry, entry, strlen((const char *) entry) + 1);
        t->argc = av.len;
        for (int32_t j = 0; j < av.len; j++) {
            LinalgArg *a = t->args + j;
            Bender x = av.items[j];
            if (bender_checktype(x, BENDER_NUMBER)) {
                a->kind = 0;
                a->number = bender_unwrap_number(x);
            } else {
                int f64 = 0, fnan = 0;
                if (!bender_tvec_raw(x, &a->data, &a->length, &f64, &fnan)) {
                    bender_sfree(tasks);
                    bender_panic("linalg/parallel: task arguments are numbers or f64/f32 tvecs");
                }
                a->kind = f64 ? 1 : 2;
                a->foreign_nan = fnan;
            }
        }
    }
    int ran = linalg_pool_run(tasks, tv.len, limit);
    char error[256];
    error[0] = 0;
    if (ran) for (int32_t i = 0; i < tv.len; i++) if (tasks[i].error[0] && !error[0]) memcpy(error, tasks[i].error, sizeof(error));
    bender_sfree(tasks);
    if (error[0]) bender_panic(error);
    return bender_wrap_boolean(ran);
}

void bender_lib_linalg_pool(BenderTable *env) {
    BenderRegExt cfuns[] = {
        BENDER_CORE_REG("linalg/parallel", cfun_linalg_parallel),
        BENDER_REG_END
    };
    bender_core_cfuns_ext(env, NULL, cfuns);
}

/* AI-authored optional C backends for the already verified auto-JIT leaf.
 * No guest strings, headers, host symbols, or pointer literals in the unit. */
#ifndef BENDER_JIT_C_LEAF_H
#define BENDER_JIT_C_LEAF_H

#if defined(BENDER_JIT_C_TINYCC)
/* libtcc's one-argument relocation API (see the pinned build recipe). */
typedef struct TCCState TCCState;
extern TCCState *tcc_new(void);
extern void tcc_delete(TCCState *);
extern int tcc_set_options(TCCState *, const char *);
extern int tcc_set_output_type(TCCState *, int);
extern int tcc_compile_string(TCCState *, const char *);
extern int tcc_relocate(TCCState *);
extern void *tcc_get_symbol(TCCState *, const char *);
extern void tcc_set_error_func(TCCState *, void *, void (*)(void *, const char *));
#elif defined(BENDER_JIT_C_CLANG)
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#endif

typedef void (*AJCLeaf)(double *);
static int aj_c_source(char *out, size_t cap, const uint32_t *w, unsigned n,
                       unsigned inputs, unsigned dirty) {
    int r = snprintf(out, cap, "void bender_jit_numeric_leaf(double *s) {\n");
    if (r < 0 || (size_t)r >= cap) return 0;
    size_t off = (size_t)r;
#define AJC_APPEND(...) do { \
    r = snprintf(out + off, cap - off, __VA_ARGS__); \
    if (r < 0 || (size_t)r >= cap - off) return 0; \
    off += (size_t)r; \
} while (0)
    for (unsigned s = 0; s < 8; ++s) {
        if ((inputs >> s) & 1) AJC_APPEND("double v%u=s[%u];\n", s, s);
        else if ((dirty >> s) & 1) AJC_APPEND("double v%u;\n", s);
    }
    for (unsigned i = 0; i < n; ++i) {
        uint32_t v = w[i];
        char op;
        switch (v & 255) {
            case JOP_ADD: case JOP_ADD_NUM: op = '+'; break;
            case JOP_SUBTRACT: case JOP_SUBTRACT_NUM: op = '-'; break;
            case JOP_MULTIPLY: case JOP_MULTIPLY_NUM: op = '*'; break;
            default: return 0;
        }
        AJC_APPEND("v%u=v%u%c v%u;\n", (v >> 8) & 255, (v >> 16) & 255, op, v >> 24);
    }
    for (unsigned s = 0; s < 8; ++s)
        if ((dirty >> s) & 1) AJC_APPEND("s[%u]=v%u;\n", s, s);
    AJC_APPEND("}\n");
#undef AJC_APPEND
    return 1;
}

#if defined(BENDER_JIT_C_TINYCC)
static pthread_mutex_t aj_tcc_lock = PTHREAD_MUTEX_INITIALIZER;
static void aj_tcc_error(void *unused, const char *message) {
    (void)unused;
    if (getenv("BENDER_JIT_REPORT")) fprintf(stderr, "tinycc-jit: %s\n", message);
}

static AJCLeaf aj_c_compile(const char *source, void **owner) {
    /* Serialize the few cold compilations, not execution of published code.
     * libtcc has global compiler state; the generated leaf does not. */
    pthread_mutex_lock(&aj_tcc_lock);
    TCCState *context = tcc_new();
    AJCLeaf fn = NULL;
    if (context) {
        tcc_set_error_func(context, NULL, aj_tcc_error);
        if (tcc_set_options(context, "-nostdinc -nostdlib -Wl,-nostdlib") == 0 &&
            tcc_set_output_type(context, 1 /* TCC_OUTPUT_MEMORY */) == 0 &&
            tcc_compile_string(context, source) == 0 && tcc_relocate(context) == 0)
            fn = (AJCLeaf)tcc_get_symbol(context, "bender_jit_numeric_leaf");
        if (fn) *owner = context;
        else tcc_delete(context);
        /* Successful contexts own their mappings until this process exits.
         * The caller admits at most eight, including on worker VMs. */
    }
    pthread_mutex_unlock(&aj_tcc_lock);
    return fn;
}
#elif defined(BENDER_JIT_C_CLANG)
static int aj_wait_clang(pid_t child) {
    uint64_t end = clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW) + UINT64_C(5000000000);
    while (clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW) < end) {
        int status;
        pid_t rc = waitpid(child, &status, WNOHANG);
        if (rc == child) return WIFEXITED(status) && WEXITSTATUS(status) == 0;
        if (rc < 0 && errno != EINTR) return 0;
        struct timespec delay = {0, 2000000};
        nanosleep(&delay, NULL);
    }
    kill(-child, SIGKILL);
    while (waitpid(child, NULL, 0) < 0 && errno == EINTR) {}
    return 0;
}

static int aj_spawn_clang(const char *c, const char *dylib) {
    char *args[] = {"/usr/bin/clang", "-O3", "-std=c99", "-fno-fast-math", "-ffp-contract=off",
                    "-fno-stack-protector", "-nostdinc", "-dynamiclib", "-Wl,-dead_strip",
                    (char *)c, "-o", (char *)dylib, NULL};
    char *env[] = {"PATH=/usr/bin:/bin", "LANG=C", "LC_ALL=C", NULL};
    posix_spawnattr_t attr;
    posix_spawn_file_actions_t io;
    if (posix_spawnattr_init(&attr)) return 0;
    if (posix_spawn_file_actions_init(&io)) { posix_spawnattr_destroy(&attr); return 0; }
    short flags = POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_CLOEXEC_DEFAULT;
    pid_t child;
    int ok = !posix_spawnattr_setflags(&attr, flags) && !posix_spawnattr_setpgroup(&attr, 0) &&
             !posix_spawn_file_actions_addopen(&io, 0, "/dev/null", O_RDONLY, 0) &&
             !posix_spawn_file_actions_addopen(&io, 1, "/dev/null", O_WRONLY, 0) &&
             !posix_spawn_file_actions_addopen(&io, 2, "/dev/null", O_WRONLY, 0) &&
             !posix_spawn(&child, args[0], &io, &attr, args, env);
    posix_spawn_file_actions_destroy(&io);
    posix_spawnattr_destroy(&attr);
    return ok && aj_wait_clang(child);
}

static AJCLeaf aj_c_compile(const char *source, void **owner) {
    char job[1024], c[1040], dylib[1040];
    size_t n = confstr(_CS_DARWIN_USER_TEMP_DIR, job, sizeof job);
    const char suffix[] = "bender-jit.XXXXXXXX";
    if (n < 2 || n + sizeof suffix > sizeof job || job[0] != '/' || job[n-2] != '/') return NULL;
    struct stat parent;
    if (stat(job, &parent) || !S_ISDIR(parent.st_mode) || parent.st_uid != geteuid() ||
        (parent.st_mode & (S_IWGRP | S_IWOTH))) return NULL;
    memcpy(job + n-1, suffix, sizeof suffix);
    if (!mkdtemp(job)) return NULL;
    snprintf(c, sizeof c, "%s/leaf.c", job);
    snprintf(dylib, sizeof dylib, "%s/leaf.dylib", job);
    int fd = open(c, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    AJCLeaf fn = NULL;
    if (fd >= 0) {
        size_t len = strlen(source);
        int written = write(fd, source, len) == (ssize_t)len;
        if (!close(fd) && written && aj_spawn_clang(c, dylib)) {
            struct stat st;
            if (!lstat(dylib, &st) && S_ISREG(st.st_mode) && st.st_size > 0 && st.st_size <= 1024 * 1024) {
                void *handle = dlopen(dylib, RTLD_NOW | RTLD_LOCAL | RTLD_FIRST);
                if (handle) {
                    fn = (AJCLeaf)dlsym(handle, "bender_jit_numeric_leaf");
                    if (fn) *owner = handle;
                    else dlclose(handle);
                }
            }
        }
    }
    unlink(c);
    unlink(dylib);
    rmdir(job);
    return fn;
}
#endif
#endif

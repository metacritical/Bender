/* AI-authored Bender adapter. Private model and request call sequence adapted
 * from Orion by @mechramc and contributors, as credited by tensor_rb:
 * https://github.com/mechramc/Orion/blob/4dcc1c2a626c9ee1f35576bd0b290d489db17d08/core/ane_runtime.m
 * Copyright (c) 2026 Murai Labs, MIT; see LICENSE-Orion at repository root. */
#import "linalg_ane_model.h"
#include "linalg_ane_stage_name.h"
#import <objc/message.h>
#import <objc/runtime.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error The private prototype may only be compiled for Apple ARM64
#endif

#define ANE_QOS 21U
static const char ane_framework[] = "/System/Library/PrivateFrameworks/AppleNeuralEngine.framework/AppleNeuralEngine";
static _Atomic(pid_t) ane_owner;
static pthread_mutex_t ane_lock = PTHREAD_MUTEX_INITIALIZER;
static Class ane_descriptor_class, ane_model_class, ane_surface_class, ane_request_class;
static BenderANEInfo ane_info;
static BenderANEError ane_probe_error;
static bool ane_probed, ane_closing;

typedef struct {
    int root_fd, dir_fd;
    char root[PATH_MAX];
    char name[ANE_STAGE_NAME_CAPACITY];
    int mil_fd;
} ANEStage;

typedef struct {
    size_t m, k, n;
    void *model;
    ANEStage stage;
} ANEProgram;
static ANEProgram ane_programs[BENDER_ANE_CACHE_MAX];

typedef id (*ANEObj0)(id, SEL);
typedef id (*ANEObj1)(id, SEL, id);
typedef id (*ANEObj3)(id, SEL, id, id, id);
typedef id (*ANEObj7)(id, SEL, id, id, id, id, id, id, id);
typedef id (*ANEWrap)(id, SEL, IOSurfaceRef);
typedef BOOL (*ANEModelCall)(id, SEL, unsigned int, id, NSError *__autoreleasing *);
typedef BOOL (*ANEModelEval)(id, SEL, unsigned int, id, id, NSError *__autoreleasing *);
typedef BOOL (*ANEUnload)(id, SEL, unsigned int, NSError *__autoreleasing *);

BenderANEStatus bender_ane_fail(BenderANEError *error, BenderANEStatus status, const char *message) {
    error->status = status;
    snprintf(error->message, sizeof(error->message), "%s", message);
    return status;
}

BenderANEStatus bender_ane_detail(BenderANEError *error, BenderANEStatus status,
                                  const char *where, NSString *detail) {
    const char *s = detail.UTF8String;
    error->status = status;
    snprintf(error->message, sizeof(error->message), "%s%s%s", where, s ? ": " : "", s ? s : "");
    return status;
}

BenderANEStatus bender_ane_enter(BenderANEError *error) {
    pid_t me = getpid(), expected = 0;
    /* Claim PID before touching the lock, so a fork while it is held (even
     * during the first probe) cannot deadlock or reuse private connections. */
    if (!atomic_compare_exchange_strong(&ane_owner, &expected, me) && expected != me)
        return bender_ane_fail(error, BENDER_ANE_FORK, "private ANE runtime cannot be used after fork; exec first");
    if (pthread_mutex_trylock(&ane_lock) != 0)
        return bender_ane_fail(error, BENDER_ANE_BUSY, "another private ANE operation is in flight");
    if (ane_closing) {
        bender_ane_leave();
        return bender_ane_fail(error, BENDER_ANE_UNAVAILABLE, "private ANE runtime is shutting down");
    }
    return BENDER_ANE_OK;
}

void bender_ane_leave(void) { pthread_mutex_unlock(&ane_lock); }
BenderANEInfo bender_ane_snapshot(void) { return ane_info; }
void bender_ane_complete(void) { if (ane_info.completed_matmuls < UINT64_MAX) ++ane_info.completed_matmuls; }

static bool ane_same_node(int fd, const struct stat *listed, mode_t type) {
    struct stat held;
    return fd >= 0 && fstat(fd, &held) == 0 && (held.st_mode & S_IFMT) == type &&
           (listed->st_mode & S_IFMT) == type && held.st_uid == geteuid() &&
           held.st_dev == listed->st_dev && held.st_ino == listed->st_ino;
}

static bool ane_stage_owned(const ANEStage *stage) {
    char resolved[PATH_MAX];
    struct stat root, directory;
    return stage->root[0] == '/' && strcmp(stage->root, "/") && ane_stage_name(stage->name) &&
           realpath(stage->root, resolved) && !strcmp(stage->root, resolved) &&
           lstat(resolved, &root) == 0 && ane_same_node(stage->root_fd, &root, S_IFDIR) &&
           fstatat(stage->root_fd, stage->name, &directory, AT_SYMLINK_NOFOLLOW) == 0 &&
           ane_same_node(stage->dir_fd, &directory, S_IFDIR) && (directory.st_mode & 077) == 0;
}

/* Remove only entries we created and can still identify. Never recurse into
 * compiler output: unknown files or a changed identity are left for review. */
static void ane_stage_close(ANEStage *stage) {
    struct stat mil;
    if (ane_stage_owned(stage)) {
        if (fstatat(stage->dir_fd, "model.mil", &mil, AT_SYMLINK_NOFOLLOW) == 0 &&
            ane_same_node(stage->mil_fd, &mil, S_IFREG))
            (void)unlinkat(stage->dir_fd, "model.mil", 0);
        (void)unlinkat(stage->root_fd, stage->name, AT_REMOVEDIR);
    }
    if (stage->mil_fd >= 0) close(stage->mil_fd);
    if (stage->dir_fd >= 0) close(stage->dir_fd);
    if (stage->root_fd >= 0) close(stage->root_fd);
}

static bool ane_stage_open(ANEStage *stage, id identifier, NSData *mil) {
    if (![identifier isKindOfClass:NSString.class]) return false;
    const char *name = [identifier UTF8String];
    const char *root = NSTemporaryDirectory().fileSystemRepresentation;
    char official[PATH_MAX], resolved[PATH_MAX];
    size_t official_len = confstr(_CS_DARWIN_USER_TEMP_DIR, official, sizeof(official));
    if (!ane_stage_name(name) || [identifier lengthOfBytesUsingEncoding:NSUTF8StringEncoding] != strlen(name) ||
        !root || root[0] != '/' || !realpath(root, stage->root) || !official_len || official_len > sizeof(official) ||
        !realpath(official, resolved) || strcmp(stage->root, resolved) || !strcmp(stage->root, "/") ||
        strlen(stage->root) + strlen(name) + sizeof("//model.mil") >= PATH_MAX)
        return false;
    memcpy(stage->name, name, strlen(name) + 1);
    stage->root_fd = open(stage->root, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    struct stat root_stat;
    if (stage->root_fd < 0 || fstat(stage->root_fd, &root_stat) != 0 ||
        root_stat.st_uid != geteuid() || (root_stat.st_mode & 022) ||
        mkdirat(stage->root_fd, stage->name, 0700) != 0)
        return false;
    stage->dir_fd = openat(stage->root_fd, stage->name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (!ane_stage_owned(stage)) return false;
    stage->mil_fd = openat(stage->dir_fd, "model.mil", O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    return stage->mil_fd >= 0 && mil.length > 0 && mil.length <= 4096 &&
           write(stage->mil_fd, mil.bytes, mil.length) == (ssize_t)mil.length;
}

static void ane_unload(id model) {
    @try {
        NSError *error = nil;
        (void)((ANEUnload)objc_msgSend)(model, @selector(unloadWithQoS:error:), ANE_QOS, &error);
    } @catch (NSException *exception) {
        (void)exception;
    }
}

static void ane_cleanup(void) {
    if (atomic_load(&ane_owner) != getpid() || pthread_mutex_trylock(&ane_lock) != 0) return;
    ane_closing = true;
    @autoreleasepool {
        for (unsigned i = 0; i < ane_info.cached_models; ++i) {
            ANEProgram *p = &ane_programs[i];
            id model = (__bridge_transfer id)p->model;
            p->model = NULL;
            ane_unload(model);
            ane_stage_close(&p->stage);
        }
        ane_info.cached_models = 0;
    }
    bender_ane_leave();
}

static bool ane_type(const char *actual, const char *expected) {
    if (!actual) return false;
    actual += strspn(actual, "rnNoORV");
    if (!strcmp(expected, "bool")) return !strcmp(actual, "c") || !strcmp(actual, "B");
    if (!strcmp(expected, "@")) return !strcmp(actual, "@") || (actual[0] == '@' && actual[1] == '"');
    return !strcmp(actual, expected);
}

static bool ane_signature(Class cls, bool is_class, SEL selector, const char *ret,
                          unsigned argc, const char *const *types) {
    Method method = is_class ? class_getClassMethod(cls, selector) : class_getInstanceMethod(cls, selector);
    if (!method || method_getNumberOfArguments(method) != argc + 2) return false;
    char *encoding = method_copyReturnType(method);
    bool pass = ane_type(encoding, ret);
    free(encoding);
    for (unsigned i = 0; pass && i < argc + 2; ++i) {
        encoding = method_copyArgumentType(method, i);
        pass = ane_type(encoding, i == 0 ? "@" : i == 1 ? ":" : types[i - 2]);
        free(encoding);
    }
    return pass;
}

static BenderANEStatus ane_initialize(BenderANEError *error) {
    if (!dlopen(ane_framework, RTLD_NOW | RTLD_LOCAL)) {
        const char *detail = dlerror();
        error->status = BENDER_ANE_UNAVAILABLE;
        snprintf(error->message, sizeof(error->message), "cannot load AppleNeuralEngine private framework: %s",
                 detail ? detail : "unknown loader error");
        return error->status;
    }
    ane_info.framework_present = true;
    ane_descriptor_class = objc_lookUpClass("_ANEInMemoryModelDescriptor");
    ane_model_class = objc_lookUpClass("_ANEInMemoryModel");
    ane_surface_class = objc_lookUpClass("_ANEIOSurfaceObject");
    ane_request_class = objc_lookUpClass("_ANERequest");
#define ANE_SIG(cls, is_class, sel, ret, argc, ...) \
    if (!ane_signature(cls, is_class, @selector(sel), ret, argc, (const char *const[]){NULL, __VA_ARGS__} + 1)) \
        return bender_ane_fail(error, BENDER_ANE_ABI, "private ANE selector absent or ABI mismatch: " #sel)
    ANE_SIG(ane_descriptor_class, true, modelWithMILText:weights:optionsPlist:, "@", 3, "@", "@", "@");
    ANE_SIG(ane_model_class, true, inMemoryModelWithDescriptor:, "@", 1, "@");
    ANE_SIG(ane_model_class, false, hexStringIdentifier, "@", 0, NULL);
    ANE_SIG(ane_model_class, false, compileWithQoS:options:error:, "bool", 3, "I", "@", "^@");
    ANE_SIG(ane_model_class, false, loadWithQoS:options:error:, "bool", 3, "I", "@", "^@");
    ANE_SIG(ane_model_class, false, evaluateWithQoS:options:request:error:, "bool", 4, "I", "@", "@", "^@");
    ANE_SIG(ane_model_class, false, unloadWithQoS:error:, "bool", 2, "I", "^@");
    ANE_SIG(ane_surface_class, true, objectWithIOSurface:, "@", 1, @encode(IOSurfaceRef));
    ANE_SIG(ane_request_class, true, requestWithInputs:inputIndices:outputs:outputIndices:weightsBuffer:perfStats:procedureIndex:,
            "@", 7, "@", "@", "@", "@", "@", "@", "@");
#undef ANE_SIG
    if (atexit(ane_cleanup) != 0)
        return bender_ane_fail(error, BENDER_ANE_UNAVAILABLE, "cannot register private ANE cleanup");
    ane_info.api_compatible = true;
    return BENDER_ANE_OK;
}

BenderANEStatus bender_ane_probe(BenderANEError *error) {
    if (!ane_probed) {
        @try { (void)ane_initialize(&ane_probe_error); }
        @catch (NSException *exception) {
            bender_ane_detail(&ane_probe_error, BENDER_ANE_EXCEPTION, "private ANE probe exception", exception.reason);
        }
        ane_probed = true;
    }
    *error = ane_probe_error;
    return error->status;
}

static NSData *ane_mil(size_t m, size_t k, size_t n) {
    NSString *input_a = [NSString stringWithFormat:@"[1,1,%zu,%zu]", m, k];
    NSString *input_b = [NSString stringWithFormat:@"[1,1,%zu,%zu]", k, n];
    NSString *result = [NSString stringWithFormat:@"[1,1,%zu,%zu]", m, n];
    NSString *text = [NSString stringWithFormat:
        @"program(1.3)\n[buildInfo = dict<string,string>({{\"coremltools-version\",\"9.0\"}})]\n"
        "{ func main<ios18>(tensor<fp32,%@> a, tensor<fp32,%@> b) {\n"
        "string half=const()[name=string(\"half\"),val=string(\"fp16\")];\n"
        "tensor<fp16,%@> x=cast(dtype=half,x=a)[name=string(\"x\")];\n"
        "tensor<fp16,%@> y=cast(dtype=half,x=b)[name=string(\"y\")];\n"
        "bool tr=const()[name=string(\"tr\"),val=bool(false)];\n"
        "tensor<fp16,%@> z=matmul(transpose_x=tr,transpose_y=tr,x=x,y=y)[name=string(\"bender_%d\")];\n"
        "string single=const()[name=string(\"single\"),val=string(\"fp32\")];\n"
        "tensor<fp32,%@> c=cast(dtype=single,x=z)[name=string(\"c\")];\n"
        "} -> (c); }", input_a, input_b, input_a, input_b, result, (int)getpid(), result];
    return [text dataUsingEncoding:NSUTF8StringEncoding];
}

id bender_ane_model(size_t m, size_t k, size_t n, BenderANEError *error) {
    for (unsigned i = 0; i < ane_info.cached_models; ++i) {
        ANEProgram *p = &ane_programs[i];
        if (p->m == m && p->k == k && p->n == n) return (__bridge id)p->model;
    }
    if (ane_info.cached_models >= BENDER_ANE_CACHE_MAX || ane_info.compile_attempts >= BENDER_ANE_ATTEMPTS_MAX) {
        bender_ane_fail(error, BENDER_ANE_LIMIT, "private ANE model cache or compile-attempt limit reached");
        return nil;
    }
    NSData *data = ane_mil(m, k, n);
    id descriptor = data ? ((ANEObj3)objc_msgSend)(ane_descriptor_class,
        @selector(modelWithMILText:weights:optionsPlist:), data, @{}, nil) : nil;
    id model = descriptor ? ((ANEObj1)objc_msgSend)(ane_model_class,
        @selector(inMemoryModelWithDescriptor:), descriptor) : nil;
    if (!model || object_getClass(model) != ane_model_class) {
        bender_ane_fail(error, BENDER_ANE_MODEL, "private ANE did not return the checked in-memory model class");
        return nil;
    }
    ANEStage stage = {.root_fd = -1, .dir_fd = -1, .mil_fd = -1};
    bool retained = false, load_started = false;
    @try {
        if (!ane_stage_open(&stage, ((ANEObj0)objc_msgSend)(model, @selector(hexStringIdentifier)), data)) {
            bender_ane_fail(error, BENDER_ANE_TEMPFILE, "could not exclusively stage private ANE model in the process temp directory");
            return nil;
        }
        NSError *detail = nil;
        ++ane_info.compile_attempts;
        if (!((ANEModelCall)objc_msgSend)(model, @selector(compileWithQoS:options:error:), ANE_QOS, @{}, &detail)) {
            bender_ane_detail(error, BENDER_ANE_COMPILE, "private ANE model compile failed", detail.localizedDescription);
            return nil;
        }
        detail = nil;
        load_started = true;
        if (!((ANEModelCall)objc_msgSend)(model, @selector(loadWithQoS:options:error:), ANE_QOS, @{}, &detail)) {
            bender_ane_detail(error, BENDER_ANE_LOAD, "private ANE model load failed", detail.localizedDescription);
            return nil;
        }
        ane_programs[ane_info.cached_models++] = (ANEProgram){m, k, n, (__bridge_retained void *)model, stage};
        retained = true;
        return model;
    } @finally {
        if (!retained) {
            if (load_started) ane_unload(model);
            ane_stage_close(&stage);
        }
    }
}

BenderANEStatus bender_ane_evaluate(id model, IOSurfaceRef a, IOSurfaceRef b, IOSurfaceRef out,
                                   BenderANEError *error) {
    ANEWrap wrap = (ANEWrap)objc_msgSend;
    id x = wrap(ane_surface_class, @selector(objectWithIOSurface:), a);
    id y = wrap(ane_surface_class, @selector(objectWithIOSurface:), b);
    id z = wrap(ane_surface_class, @selector(objectWithIOSurface:), out);
    id req = x && y && z ? ((ANEObj7)objc_msgSend)(ane_request_class,
        @selector(requestWithInputs:inputIndices:outputs:outputIndices:weightsBuffer:perfStats:procedureIndex:),
        @[x, y], @[@0, @1], @[z], @[@0], nil, nil, @0) : nil;
    if (!req) return bender_ane_fail(error, BENDER_ANE_REQUEST, "private ANE did not construct an IOSurface request");
    NSError *detail = nil;
    if (!((ANEModelEval)objc_msgSend)(model, @selector(evaluateWithQoS:options:request:error:), ANE_QOS, @{}, req, &detail))
        return bender_ane_detail(error, BENDER_ANE_EVALUATE, "private ANE synchronous evaluate failed", detail.localizedDescription);
    if (ane_info.successful_evaluations < UINT64_MAX) ++ane_info.successful_evaluations;
    return BENDER_ANE_OK;
}

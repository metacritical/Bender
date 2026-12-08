/* AI-authored targeted probe. No private work until --evaluate is passed. */
#include "../../src/core/linalg_ane.h"
#include "../../src/core/linalg_ane_stage_name.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static void stage_names(void) {
    assert(!ane_stage_name(NULL) && !ane_stage_name("") && !ane_stage_name("../abc"));
    assert(!ane_stage_name("/abc") && !ane_stage_name("ab%c") && !ane_stage_name("abc_"));
    assert(ane_stage_name("A0b9"));
    char name[196];
    memset(name, 'F', 195);
    name[195] = 0;
    assert(!ane_stage_name(name));
    name[194] = 0;
    assert(!ane_stage_name(name));
    name[64] = name[129] = '_';
    assert(ane_stage_name(name));
    name[193] = '_';
    assert(!ane_stage_name(name));
    name[193] = 'A';
    name[70] = 'G';
    assert(!ane_stage_name(name));
}

static void invalid_inputs(void) {
    float a = 1, b = 1, c = 0;
    BenderANEError error = {0};
    assert(bender_ane_matmul(&a, 1, &b, 1, &c, 1, 0, 1, 1, &error) == BENDER_ANE_ARGUMENT);
    assert(bender_ane_matmul(&a, 1, &b, 1, &c, 1, SIZE_MAX, 1, 1, &error) == BENDER_ANE_ARGUMENT);
    assert(bender_ane_matmul(&a, 0, &b, 1, &c, 1, 1, 1, 1, &error) == BENDER_ANE_ARGUMENT);
    assert(bender_ane_matmul(NULL, 1, &b, 1, &c, 1, 1, 1, 1, &error) == BENDER_ANE_ARGUMENT);
    a = INFINITY;
    assert(bender_ane_matmul(&a, 1, &b, 1, &c, 1, 1, 1, 1, &error) == BENDER_ANE_ARGUMENT);
    a = NAN;
    assert(bender_ane_matmul(&a, 1, &b, 1, &c, 1, 1, 1, 1, &error) == BENDER_ANE_ARGUMENT);
    a = -65505.0f;
    assert(bender_ane_matmul(&a, 1, &b, 1, &c, 1, 1, 1, 1, &error) == BENDER_ANE_ARGUMENT);
    assert(c == 0);
}

static void check_fork(void) {
    pid_t child = fork();
    assert(child >= 0);
    if (!child) {
        BenderANEInfo info;
        _exit(bender_ane_info(&info, NULL) == BENDER_ANE_FORK ? 0 : 1);
    }
    int status;
    assert(waitpid(child, &status, 0) == child);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    stage_names();
    invalid_inputs();
    if (argc == 1) { puts("validation cases passed before probing"); return 0; }
    bool evaluate = argc == 2 && !strcmp(argv[1], "--evaluate");
    if (!evaluate && (argc != 2 || strcmp(argv[1], "--probe"))) return 2;
    BenderANEInfo info;
    BenderANEError error;
    BenderANEStatus status = bender_ane_info(&info, &error);
    printf("probe status=%d framework=%d api=%d hardware=unknown attempts=%u reason=%s\n",
           status, info.framework_present, info.api_compatible, info.compile_attempts, error.message);
    assert(!info.compile_attempts && !info.successful_evaluations && !info.completed_matmuls);
    check_fork();
    if (status != BENDER_ANE_OK || !evaluate) return status != BENDER_ANE_OK;
    float a[64] = {0}, b[64] = {0}, c[64] = {0};
    for (unsigned i = 0; i < 8; ++i) a[i * 8 + i] = (float)i + 1.0032f;
    for (unsigned i = 0; i < 64; ++i) b[i] = ((float)i - 32.0f) * 0.091f;
    status = bender_ane_matmul(a, 64, b, 64, c, 64, 8, 8, 8, &error);
    printf("matmul status=%d reason=%s\n", status, error.message);
    assert(bender_ane_info(&info, NULL) == BENDER_ANE_OK);
    printf("attempts=%u cache=%u private-evaluate-true=%llu valid-readbacks=%llu hardware=unknown\n",
           info.compile_attempts, info.cached_models, (unsigned long long)info.successful_evaluations,
           (unsigned long long)info.completed_matmuls);
    if (status != BENDER_ANE_OK) return 1;
    assert(info.compile_attempts == 1 && info.cached_models == 1 &&
           info.successful_evaluations == 1 && info.completed_matmuls == 1);
    float max_abs = 0;
    for (unsigned i = 0; i < 64; ++i) {
        float af = (float)(_Float16)a[(i / 8) * 9];
        float bf = (float)(_Float16)b[i];
        float expected = (float)(_Float16)(af * bf);
        max_abs = fmaxf(max_abs, fabsf(expected - c[i]));
        assert(isfinite(c[i]) && fabsf(expected - c[i]) <= 0.001f + 0.001f * fabsf(expected));
    }
    printf("fp16-quantized CPU comparison max_abs=%g sample=%g\n", max_abs, c[0]);
    return 0;
}

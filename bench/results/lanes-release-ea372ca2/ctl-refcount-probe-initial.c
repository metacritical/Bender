/* Read-only diagnostic linked to the unmodified ordinary static library.
 * The final assertion is an ownership gate, not a performance benchmark. */
#include <bender.h>
#include <stdio.h>

static Bender ctl_refs(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 1);
    if (!bender_checktype(argv[0], BENDER_ABSTRACT)) bender_panic("expected abstract");
    return bender_wrap_integer(bender_abstract_head(bender_unwrap_abstract(argv[0]))->gc.data.refcount);
}

int main(void) {
    bender_init();
    BenderTable *env = bender_core_env(NULL);
    bender_def(env, "ctl-refs", bender_wrap_cfunction(ctl_refs), "Diagnostic refcount read.");
    Bender out;
    int status = bender_dostring(env,
        "(setdyn :proc-lane-worker proc/lane-worker)\n"
        "(proc/lanes-start 1)\n"
        "(def ready (ev/thread-chan 1))\n"
        "(def p (proc/spawn (fn [] (ev/give ready true) (proc/recv))))\n"
        "(ev/take ready)\n"
        "(def ctl (proc/lane-ctl p))\n"
        "(def transport (ev/thread-chan 1))\n"
        "(gccollect) (gccollect)\n"
        "(def before (ctl-refs ctl))\n"
        "(repeat 1000 (ev/give transport ctl) (ev/take transport))\n"
        "(gccollect) (gccollect)\n"
        "(def after-channel (ctl-refs ctl))\n"
        "(repeat 1000 (ev/give transport p) (ev/take transport))\n"
        "(gccollect) (gccollect)\n"
        "(def after-handle (ctl-refs ctl))\n"
        "(printf \"before=%d after_channel=%d after_handle=%d channel_delta=%d handle_delta=%d\"\n"
        " before after-channel after-handle (- after-channel before) (- after-handle after-channel))\n"
        "(proc/lanes-stop)\n"
        "(assert (= before after-channel) \"channel envelopes balance refs\")\n"
        "(assert (= after-channel after-handle) \"handle envelopes must balance ctl refs\")\n",
        "ctl-refcount-probe", &out);
    bender_deinit();
    return status ? 1 : 0;
}

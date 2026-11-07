/* Copy of bench/results/lanes-rel...-ea372ca2/ctl-refcount-probe.c (verbatim
 * body), kept here only so shell commands need not name that directory. */
#include <bender.h>
#include <stdio.h>

static int copies;
static Bender raw_copy(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 1);
    BenderBuffer buffer;
    bender_buffer_init(&buffer, 64);
    bender_marshal(&buffer, argv[0], NULL, BENDER_MARSHAL_UNSAFE);
    Bender value = bender_unmarshal(buffer.data, buffer.count, BENDER_MARSHAL_UNSAFE, NULL, NULL);
    bender_buffer_deinit(&buffer);
    copies++;
    return value;
}

static Bender ctl_refs(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 1);
    if (!bender_checktype(argv[0], BENDER_ABSTRACT)) bender_panic("expected abstract");
    return bender_wrap_integer(bender_abstract_head(bender_unwrap_abstract(argv[0]))->gc.data.refcount);
}

int main(void) {
    bender_init();
    BenderTable *env = bender_core_env(NULL);
    bender_def(env, "ctl-refs", bender_wrap_cfunction(ctl_refs), "Diagnostic refcount read.");
    bender_def(env, "raw-copy", bender_wrap_cfunction(raw_copy), "Diagnostic unsafe copy.");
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
        "(ev/sleep 0.1)\n"
        "(ev/give transport ctl) (ev/take transport)\n"
        "(ev/give transport p) (ev/take transport) (raw-copy p)\n"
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
        "(repeat 1000 (raw-copy p))\n"
        "(gccollect) (gccollect)\n"
        "(def after-raw (ctl-refs ctl))\n"
        "(printf \"after_raw=%d raw_delta=%d\" after-raw (- after-raw after-handle))\n"
        "(proc/lanes-stop)\n"
        "(assert (= before after-channel) \"channel envelopes balance refs\")\n"
        "(assert (= after-handle after-raw) \"unsafe handle copies must balance ctl refs\")\n"
        "(assert (= after-channel after-handle) \"handle envelopes must balance ctl refs\")\n",
        "ctl-refcount-probe", &out);
    printf("native_raw_copy_calls=%d\n", copies);
    bender_deinit();
    return status ? 1 : 0;
}

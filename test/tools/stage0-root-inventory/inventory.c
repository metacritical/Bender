/* AI-authored bounded frame experiment, not an exhaustive root-path proof. */
#include "state.h"
#include "gc.h"
#include "fiber.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void stage0_pointer_publication(volatile Bender *slots);
static void require(int x, const char *m) { if (!x) { fprintf(stderr, "FAIL %s\n", m); exit(1); } }
static void setup(BenderFiber *f, BenderArray *weak, int mutant) {
    BenderArray *a = bender_array(1), *b = bender_array(1);
    require(a != b, "distinct A/B");
    bender_array_push(a, bender_wrap_integer(11));
    bender_array_push(b, bender_wrap_integer(22));
    bender_array_push(weak, bender_wrap_array(a));
    bender_array_push(weak, bender_wrap_array(b));
    Bender *slots = f->data + f->frame;
    slots[0] = bender_wrap_array(b);
    slots[1] = bender_wrap_nil();
    if (mutant) slots[0] = bender_wrap_nil(); /* omit authoritative destination store */
    else stage0_pointer_publication(slots);
}
static void inventory(BenderFiber *f, int held) {
    int i = f->frame, end = f->stackstart - BENDER_FRAME_SIZE, frames = 0, slots = 0, arrays = 0;
    require(f->stacktop == f->stackstart, "empty argument stack");
    require(bender_checktype(f->last_value, BENDER_NIL) && bender_checktype(f->in_value, BENDER_NIL) && bender_checktype(f->out_payload, BENDER_NIL), "fiber value fields nil");
    while (i > 0) {
        BenderStackFrame *fr = (BenderStackFrame *)(f->data + i - BENDER_FRAME_SIZE);
        require(fr->env == NULL, "no frame environment");
        for (int k = i; k < end; ++k) { ++slots; if (bender_checktype(f->data[k], BENDER_ARRAY)) ++arrays; else require(bender_checktype(f->data[k], BENDER_NIL), "other frame slots nil"); }
        ++frames; end = i - BENDER_FRAME_SIZE; i = fr->prevframe;
    }
    require(frames == 1 && slots >= 2 && arrays == held, "frame inventory");
    printf("frame_count=%d slots=%d array_slots=%d root_count=%zu shadow_count=%zu roots=", frames, slots, arrays, bender_vm.root_count, bender_vm.shadow_count);
    for (size_t n = 0; n < bender_vm.root_count; ++n) printf("%s%s", n ? "," : "", bender_type_names[bender_type(bender_vm.roots[n])]);
    puts("");
}
int main(int argc, char **argv) {
    int mutant = argc > 1 && !strcmp(argv[1], "mutant");
    require(!bender_init(), "init");
    BenderTable *env = bender_core_env(NULL); bender_gcroot(bender_wrap_table(env));
    Bender fn; require(!bender_dostring(env, "(fn [a b] nil)", "inventory", &fn), "compile"); bender_gcroot(fn);
    Bender args[2] = {bender_wrap_nil(), bender_wrap_nil()};
    BenderFiber *f = bender_fiber(bender_unwrap_function(fn), 16, 2, args); require(f != NULL, "fiber"); bender_gcroot(bender_wrap_fiber(f));
    BenderArray *weak = bender_array_weak(2); bender_gcroot(bender_wrap_array(weak));
    setup(f, weak, mutant); inventory(f, !mutant);
    bender_collect_minor(); bender_collect_fiber_minor(f); int kind = bender_fiber_minor_last_kind;
    bender_collect();
    /* First and only observations of weak referents are after the major. */
    int ap = !bender_checktype(weak->data[0], BENDER_NIL), bp = !bender_checktype(weak->data[1], BENDER_NIL);
    printf("mode=%s A=%d B=%d fiber_kind=%d\n", mutant ? "mutant" : "holder", ap, bp, kind);
    require(!ap && bp == !mutant, "post-major A/B calibration");
    bender_fiber_popframe(f); require(f->frame == 0 && f->stackstart == f->stacktop, "frame popped");
    bender_collect(); bender_collect();
    require(bender_checktype(weak->data[1], BENDER_NIL), "post-pop B cleared");
    bender_deinit(); return 0;
}

/* Plain abstracts must not consult threaded-only header state. Exercise both
 * slab and malloc-large storage deterministically by seeding that irrelevant
 * field, not by depending on allocator residue. Also wrap the real channel
 * hooks to check that plain AND threaded channel queues finalize exactly once.
 *
 * cc -O2 -g -Isrc/include -Isrc/conf -Isrc/core \
 *   test/c/test-abstract-finalizers.c build/libbender.a \
 *   -lm -lpthread -ldl -o tmp/test-abstract-finalizers
 * argv[1] = plain (default), threaded, or shutdown.
 */
#include <bender.h>
#include "state.h"
#include "gc.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define N 2000
static int finalized[N], perthread[N];
static int gc_count, perthread_count;
static BenderAbstractType counted_type, counted_channel_type;
static void *objects[N];

static int count_gc(void *p, size_t n) {
    (void) n;
    int id = *(int *) p;
    assert(id >= 0 && id < N);
    assert(++finalized[id] == 1);
    gc_count++;
    return 0;
}
static int count_perthread(void *p, size_t n) {
    (void) n;
    int id = *(int *) p;
    assert(++perthread[id] == 1);
    perthread_count++;
    return 0;
}
static int channel_id(void *p) {
    for (int i = 0; i < N; i++) if (objects[i] == p) return i;
    assert(0 && "unknown channel");
    return -1;
}
static int channel_gc(void *p, size_t n) {
    assert(++finalized[channel_id(p)] == 1);
    gc_count++;
    return bender_channel_type.gc(p, n);
}
static int channel_perthread(void *p, size_t n) {
    assert(++perthread[channel_id(p)] == 1);
    perthread_count++;
    return bender_channel_type.gcperthread(p, n);
}
static void reset_counts(void) {
    memset(finalized, 0, sizeof(finalized));
    memset(perthread, 0, sizeof(perthread));
    gc_count = perthread_count = 0;
}
static void check_counts(const char *label) {
    printf("%s gc=%d perthread=%d expected=%d\n", label, gc_count, perthread_count, N);
    fflush(stdout);
    assert(gc_count == N && perthread_count == N);
}
int main(int argc, char **argv) {
    int threaded = argc > 1 && !strcmp(argv[1], "threaded");
    int shutdown = argc > 1 && !strcmp(argv[1], "shutdown");
    assert(!bender_init());
    counted_type.name = "test/finalizer";
    counted_type.gc = count_gc;
    counted_type.gcperthread = count_perthread;
    if (!threaded && !shutdown) {
        for (int i = 0; i < N; i++) {
            int *p = bender_abstract(&counted_type, i % 2 ? 2048 : sizeof(int));
            *p = i;
            BenderAbstractHead *h = bender_abstract_head(p);
            assert(bender_gc_type(h) == BENDER_MEMORY_ABSTRACT);
            h->teardown_started = 7; /* not part of a plain abstract's contract */
        }
        bender_collect();
        bender_collect();
        check_counts("plain slab+large");
        reset_counts();
    }
    counted_channel_type = bender_channel_type;
    counted_channel_type.gc = channel_gc;
    counted_channel_type.gcperthread = channel_perthread;
    for (int i = 0; i < N; i++) {
        BenderChannel *c = threaded || shutdown ? bender_channel_make_threaded(1) : bender_channel_make(1);
        objects[i] = c;
        BenderAbstractHead *h = bender_abstract_head(c);
        h->type = &counted_channel_type;
        assert(!bender_channel_give(c, bender_wrap_integer(i)));
        if (!threaded && !shutdown) h->teardown_started = 7;
    }
    if (shutdown) {
        bender_deinit();
    } else {
        bender_collect();
        bender_loop(); /* drain home-routed threaded teardown callbacks */
        bender_collect();
        bender_loop();
        check_counts(threaded ? "threaded channels" : "plain channels");
        bender_deinit();
    }
    check_counts(shutdown ? "shutdown channels" : "after shutdown (no duplicates)");
    return 0;
}

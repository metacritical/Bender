/* AI-authored publication stress, also run with ThreadSanitizer. No thread
 * sees another's VM frames. All contend for the same immutable code slot. */
#define bender_execmem_seal test_seal
#include <bender-auto-jit.h>
#undef bender_execmem_seal
#include <assert.h>
#ifdef BENDER_DIRECT_JIT
enum { THREADS = 8 };
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t gate = PTHREAD_COND_INITIALIZER;
static unsigned waiting, finished;
static int delay_publication;

/* AI-authored: force the publisher to be descheduled while BUILDING.
 * All other threads must be able to finish their entire fallback pass. */
BENDER_API int bender_execmem_seal(void *, size_t);
int test_seal(void *p, size_t bytes) {
    if (delay_publication) {
        pthread_mutex_lock(&lock);
        while (finished < THREADS - 1) pthread_cond_wait(&gate, &lock);
        pthread_mutex_unlock(&lock);
    }
    return bender_execmem_seal(p, bytes);
}

static void *worker(void *unused) {
    (void)unused;
    uint32_t words[9];
    BenderFuncDef d = {0};
    d.arity = d.min_arity = d.max_arity = 2;
    d.slotcount = 3;
    d.bytecode = words;
    d.bytecode_length = 9;
    for (int i = 0; i < 8; i++)
        words[i] = JOP_ADD | (2u << 8) | ((i ? 2u : 0u) << 16) | (1u << 24);
    words[8] = JOP_RETURN | (2u << 8);
    pthread_mutex_lock(&lock);
    if (++waiting == THREADS) pthread_cond_broadcast(&gate);
    while (waiting < THREADS) pthread_cond_wait(&gate, &lock);
    pthread_mutex_unlock(&lock);
    unsigned hits = 0;
    for (unsigned i = 0; i < 65536; ++i) {
        Bender s[3];
        s[0] = bender_wrap_number(i % 64);
        s[1] = bender_wrap_number(0.5);
        s[2] = bender_wrap_number(-1);
        if (aj_enter(&d, s)) {
            ++hits;
            assert(bender_unwrap_number(s[2]) == i % 64 + 4);
        } else assert(bender_unwrap_number(s[2]) == -1);
    }
    /* Zero hits is legal while another thread is compiling. After every
     * worker has finished, publication and execution are both mandatory. */
    pthread_mutex_lock(&lock);
    if (delay_publication && finished < THREADS - 1) assert(hits == 0);
    if (++finished >= THREADS - 1) pthread_cond_broadcast(&gate);
    while (finished < THREADS) pthread_cond_wait(&gate, &lock);
    pthread_mutex_unlock(&lock);
    Bender s[3] = {bender_wrap_number(2), bender_wrap_number(0.5), bender_wrap_number(-1)};
    assert(aj_enter(&d, s) == 8);
    assert(bender_unwrap_number(s[2]) == 6);
    /* The colliding shape must not execute the old instructions. */
    words[3] = JOP_SUBTRACT | (2u << 8) | (2u << 16) | (1u << 24);
    assert(!aj_enter(&d, s));
    assert(bender_unwrap_number(s[2]) == 6);
    return NULL;
}

int main(int argc, char **argv) {
    pthread_t threads[THREADS];
    delay_publication = argc == 2 && !strcmp(argv[1], "delay");
    aj_owner = pthread_self();
    aj_reporting = 1;
    for (int i = 0; i < THREADS; i++) assert(!pthread_create(&threads[i], NULL, worker, NULL));
    for (int i = 0; i < THREADS; i++) assert(!pthread_join(threads[i], NULL));
    assert(AJ_READ(aj_workers) == THREADS && AJ_READ(aj_published) == 1);
    aj_report();
    return 0;
}
#else
int main(void) { return 77; }
#endif

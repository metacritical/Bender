/* Inject short reads after a chosen byte, keeping real regular and pipe
 * descriptors for admission. AI-authored by OpenAI GPT-6.3 Astra. */
#include "../../src/core/bender-features.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static FILE *subject;
static size_t available, largest;
static int inject, failed;

static size_t probe_read(void *ptr, size_t size, size_t count, FILE *file) {
    if (file != subject) return fread(ptr, size, count, file);
    assert(size == 1);
    if (count > largest) largest = count;
    size_t take = count < available ? count : available;
    memset(ptr, 0x71, take);
    available -= take;
    failed = inject && take < count;
    return take;
}

static int probe_error(FILE *file) {
    return file == subject ? failed : ferror(file);
}

#undef fread
#undef ferror
#define fread probe_read
#define ferror probe_error
#include IO_BATCH_AMALGAMATION

static void check_read(Bender source, int request, int error, int bytes, int max_read) {
    BenderBuffer *buf = bender_buffer(524305);
    bender_buffer_push_u8(buf, 17);
    Bender args[] = {source, request ? bender_wrap_integer(request) : bender_ckeywordv("all"),
                     bender_wrap_buffer(buf)};
    subject = bender_unwrapfile(source, NULL);
    available = (size_t)bytes;
    largest = 0;
    failed = 0;
    inject = error;
    BenderTryState state;
    BenderSignal status = bender_try(&state);
    if (!status) {
        Bender out = cfun_io_fread(3, args);
        assert(bender_unwrap_buffer(out) == buf);
    }
    bender_restore(&state);
    subject = NULL;
    assert(status == (error ? BENDER_SIGNAL_ERROR : BENDER_SIGNAL_OK));
    assert(largest == (size_t)max_read && !available);
    int published = error ? (request ? 0 : bytes - bytes % 4096) : bytes;
    assert(buf->count == published + 1 && buf->data[0] == 17);
    for (int i = 1; i <= published; ++i) assert(buf->data[i] == 0x71);
}

int main(void) {
    bender_init();
    FILE *regular = tmpfile();
    assert(regular);
    Bender src = bender_makefile(regular, BENDER_FILE_READ);
    bender_gcroot(src);
    check_read(src, 0, 0, 400001, 262144);
    check_read(src, 0, 1, 4095, 4096);
    check_read(src, 0, 1, 4096, 262144);
    check_read(src, 0, 1, 12288 + 77, 262144);
    check_read(src, 0, 1, 300000, 262144);
    check_read(src, 30001, 1, 12288 + 77, 30001);
    check_read(src, 30001, 0, 12288 + 77, 30001);
    int ends[2];
    assert(pipe(ends) == 0);
    close(ends[1]);
    FILE *stream = fdopen(ends[0], "r");
    assert(stream);
    Bender pipe_src = bender_makefile(stream, BENDER_FILE_READ);
    bender_gcroot(pipe_src);
    check_read(pipe_src, 0, 0, 400001, 4096);
    check_read(pipe_src, 0, 1, 12288 + 77, 4096);
    bender_gcunroot(pipe_src);
    bender_gcunroot(src);
    bender_deinit();
    puts("PASS regular/pipe read sizes, errors, prefixes and explicit lengths");
    return 0;
}

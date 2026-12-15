/* AI-authored mixed-version regression. The ABI 4 fixture freezes the old
 * layout and the old entry's version/size guard; it exports only the
 * original entry symbol. The other build links the real current runtime. */
#include <bender-native-frame.h>
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#ifdef NDEBUG
#error "Mixed-version checks require assertions"
#endif

typedef struct {
    BenderFiber *f;
    BenderVM *vm;
    const volatile uint32_t *okp, *profilep;
    BenderCFunction cf_new_filled;
    BenderNativePollCache poll;
    uint32_t *exitpc;
    uint32_t status, depth;
    char **ytop;
} NfCtxV4;

#ifdef NATIVE_FRAME_ENTRY_C
static unsigned entries;

BENDER_API int bender_native_frame_enter(NfCtx *cx, BenderFiber *f, uint32_t version, uint32_t size) {
    (void)cx;
    (void)f;
    ++entries;
    return version == 4u && size == (uint32_t)sizeof(NfCtxV4);
}

static BenderNativeStep current_entry(NfCtx *cx, BenderFiber *f) {
#include NATIVE_FRAME_ENTRY_C
    return BENDER_NATIVE_FRAME;
}

int main(void) {
    NfCtx cx, untouched;
    memset(&cx, 0xA5, sizeof(cx));
    memcpy(&untouched, &cx, sizeof(cx));
    assert(bender_native_frame_enter(&cx, NULL, 4u, sizeof(NfCtxV4)));
    assert(current_entry(&cx, NULL) == BENDER_NATIVE_VM);
    assert(entries == 2);
    assert(!memcmp(&cx, &untouched, sizeof(cx)));
    puts("record light ABI: current emitted entry links against ABI 4 and falls back");
}
#else
static BenderNativeStep legacy_entry(NfCtxV4 *old, BenderFiber *f) {
    if (!bender_native_frame_enter((NfCtx *)old, f, 4u, (uint32_t)sizeof(*old)))
        return BENDER_NATIVE_VM;
    return BENDER_NATIVE_FRAME;
}

int main(void) {
    union {
        NfCtx alignment;
        struct {
            NfCtxV4 context;
            unsigned char guard[sizeof(NfCtx)];
        } old;
    } storage, untouched;
    assert(sizeof(NfCtxV4) == offsetof(NfCtx, gc));
    memset(&storage, 0xA5, sizeof(storage));
    memcpy(&untouched, &storage, sizeof(storage));
    assert(legacy_entry(&storage.old.context, NULL) == BENDER_NATIVE_VM);
    assert(!memcmp(&storage, &untouched, sizeof(storage)));
    /* Even a current version tag must be refused with the old buffer size. */
    assert(!bender_native_frame_enter((NfCtx *)&storage.old.context, NULL,
                                     BENDER_NATIVE_FRAME_GC_VERSION, sizeof(NfCtxV4)));
    assert(!memcmp(&storage, &untouched, sizeof(storage)));
    assert(!bender_native_frame_enter(NULL, NULL, 4u, sizeof(NfCtxV4)));
    assert(!bender_native_frame_enter(NULL, NULL, BENDER_NATIVE_FRAME_GC_VERSION, sizeof(NfCtxV4)));
    puts("record light ABI: current runtime refuses ABI 4 without writing the old context");
}
#endif

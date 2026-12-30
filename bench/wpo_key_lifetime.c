/*
 * Included only in the injected key-work amalgamation. Track unreclaimed
 * slices by exact GC-header address in libc memory, outside the VM's roots.
 * AI-authored by OpenAI GPT-6.2 Sol Fast.
 */
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    uintptr_t address;
    size_t request_bytes;
    int ever_stored;
} KeyWorkSlice;

static BENDER_THREAD_LOCAL KeyWorkSlice *key_work_slices;
static BENDER_THREAD_LOCAL size_t key_work_capacity;
static BENDER_THREAD_LOCAL int key_work_finished;
static BENDER_THREAD_LOCAL const char *key_work_gc_kind;
static BENDER_THREAD_LOCAL unsigned long long key_work_gc_reclaimed_before;
static BENDER_THREAD_LOCAL unsigned long long key_work_gc_bytes_before;
static BENDER_THREAD_LOCAL unsigned long long key_work_gc_keys_before;

static void key_work_require(int condition, const char *message) {
    if (!condition) {
        fprintf(stderr, "key-work error: %s\n", message);
        abort();
    }
}

static size_t key_work_home(uintptr_t address, size_t mask) {
    uint64_t bits = address;
    bits ^= bits >> 17;
    bits *= UINT64_C(0x9e3779b97f4a7c15);
    return (size_t) (bits ^ (bits >> 32)) & mask;
}

static size_t key_work_find(const KeyWorkSlice *slots, size_t mask, uintptr_t address) {
    size_t i = key_work_home(address, mask);
    while (slots[i].address && slots[i].address != address)
        i = (i + 1) & mask;
    return i;
}

static void key_work_grow(void) {
    size_t capacity = key_work_capacity ? 2 * key_work_capacity : 1024;
    key_work_require(capacity > key_work_capacity && capacity <= SIZE_MAX / sizeof(KeyWorkSlice),
                     "slice registry capacity overflow");
    KeyWorkSlice *slots = calloc(capacity, sizeof(*slots));
    key_work_require(slots != NULL, "cannot allocate slice registry");
    for (size_t i = 0; i < key_work_capacity; i++) {
        KeyWorkSlice slice = key_work_slices[i];
        if (slice.address)
            slots[key_work_find(slots, capacity - 1, slice.address)] = slice;
    }
    free(key_work_slices);
    key_work_slices = slots;
    key_work_capacity = capacity;
}

static KeyWorkSlice *key_work_lookup(uintptr_t address) {
    if (!address || !key_work_capacity) return NULL;
    size_t i = key_work_find(key_work_slices, key_work_capacity - 1, address);
    return key_work_slices[i].address ? key_work_slices + i : NULL;
}

/* String data and its GC header have different addresses. Normalize at
 * put sites so an equal string with different storage remains distinct. */
static uintptr_t key_work_string_address(Bender value) {
    if (!bender_checktype(value, BENDER_STRING)) return 0;
    BenderStringHead *head = bender_string_head(bender_unwrap_string(value));
    return (uintptr_t) &head->gc;
}

static Bender key_work_slice(Bender value, int native) {
    if (key_work_finished) return value;
    BenderStringHead *head = bender_string_head(bender_unwrap_string(value));
    uintptr_t address = (uintptr_t) &head->gc;
    size_t bytes = sizeof(*head) + (size_t) head->length + 1;
    if (key_work.slices_remaining >= key_work_capacity / 2)
        key_work_grow();
    size_t i = key_work_find(key_work_slices, key_work_capacity - 1, address);
    key_work_require(!key_work_slices[i].address, "slice address reused before release");
    key_work_slices[i] = (KeyWorkSlice) {address, bytes, 0};
    key_work.slices++;
    key_work.native_slices += native;
    key_work.slice_bytes += (size_t) head->length;
    key_work.slice_request_bytes += bytes;
    key_work.slices_remaining++;
    key_work.slice_request_bytes_remaining += bytes;
    if (key_work.slices_remaining > key_work.slices_high_water)
        key_work.slices_high_water = key_work.slices_remaining;
    if (key_work.slice_request_bytes_remaining > key_work.slice_request_bytes_high_water)
        key_work.slice_request_bytes_high_water = key_work.slice_request_bytes_remaining;
    return value;
}

static void key_work_release(uintptr_t address) {
    KeyWorkSlice *slice = key_work_lookup(address);
    if (!slice) return;
    key_work_require(key_work_gc_kind != NULL, "slice released outside collection");
    key_work.slices_reclaimed++;
    key_work.slices_remaining--;
    key_work.slice_request_bytes_reclaimed += slice->request_bytes;
    key_work.slice_request_bytes_remaining -= slice->request_bytes;
    key_work.stored_slice_keys_reclaimed += slice->ever_stored;
    key_work.stored_slice_keys_remaining -= slice->ever_stored;

    /* Backshift only entries whose linear probe passed through the hole.
     * Removing an address before the slot is recyclable gives a later birth
     * at that address its own entry and no inherited key history. */
    size_t hole = (size_t) (slice - key_work_slices);
    size_t mask = key_work_capacity - 1;
    for (size_t i = (hole + 1) & mask; key_work_slices[i].address; i = (i + 1) & mask) {
        size_t home = key_work_home(key_work_slices[i].address, mask);
        if (((hole - home) & mask) < ((i - home) & mask)) {
            key_work_slices[hole] = key_work_slices[i];
            hole = i;
        }
    }
    key_work_slices[hole] = (KeyWorkSlice) {0};
}

static void key_work_insert(Bender key, Bender stored) {
    uintptr_t address = key_work_string_address(key);
    KeyWorkSlice *slice = key_work_lookup(address);
    if (!slice) return;
    key_work_require(address == key_work_string_address(stored), "slice insert stored a different key");
    key_work.slice_key_insertions++;
    if (!slice->ever_stored) {
        slice->ever_stored = 1;
        key_work.slice_keys_ever_stored++;
        key_work.stored_slice_keys_remaining++;
    }
}

static void key_work_update(Bender key, Bender before, Bender after, int reused) {
    uintptr_t query = key_work_string_address(key);
    if (!query || key_work_finished) return;
    uintptr_t previous = key_work_string_address(before);
    key_work_require(previous != 0, "string-key hit without a stored string");
    key_work.reused_stores += reused;
    key_work.string_key_replacements += previous != key_work_string_address(after);
    if (!key_work_lookup(query)) return;
    key_work.slice_key_updates++;
    if (previous != query) {
        key_work.slice_key_distinct_updates++;
        key_work.slice_key_distinct_reused_stores += reused;
    }
}

static void key_work_gc_begin(const char *kind) {
    if (key_work_finished) return;
    key_work_require(key_work_gc_kind == NULL, "overlapping collection");
    key_work_gc_kind = kind;
    key_work_gc_reclaimed_before = key_work.slices_reclaimed;
    key_work_gc_bytes_before = key_work.slice_request_bytes_reclaimed;
    key_work_gc_keys_before = key_work.stored_slice_keys_reclaimed;
}

static void key_work_gc_end(void) {
    if (key_work_finished) return;
    key_work_require(key_work_gc_kind != NULL, "missing collection begin");
    fprintf(stderr, "key-work-gc %s %llu %llu %llu %llu %llu %llu %llu %llu %llu %llu\n",
            key_work_gc_kind, ++key_work.gc_cycles, key_work.slices, key_work.slice_request_bytes,
            key_work.slice_keys_ever_stored,
            key_work.slices_reclaimed - key_work_gc_reclaimed_before,
            key_work.slice_request_bytes_reclaimed - key_work_gc_bytes_before,
            key_work.stored_slice_keys_reclaimed - key_work_gc_keys_before,
            key_work.slices_remaining, key_work.slice_request_bytes_remaining,
            key_work.stored_slice_keys_remaining);
    key_work_gc_kind = NULL;
}

static void key_work_finish(void) {
    key_work_require(key_work_gc_kind == NULL, "teardown during collection");
    unsigned long long remaining = 0, bytes = 0, keys = 0;
    for (size_t i = 0; i < key_work_capacity; i++) {
        const KeyWorkSlice *slice = key_work_slices + i;
        if (!slice->address) continue;
        key_work_require(slice == key_work_lookup(slice->address), "invalid slice registry probe chain");
        remaining++;
        bytes += slice->request_bytes;
        keys += slice->ever_stored;
    }
    key_work_require(remaining == key_work.slices_remaining &&
                     bytes == key_work.slice_request_bytes_remaining &&
                     keys == key_work.stored_slice_keys_remaining, "slice registry totals disagree");
    key_work.slice_request_overhead = sizeof(BenderStringHead) + 1;
    key_work_finished = 1;
    free(key_work_slices);
    key_work_slices = NULL;
    key_work_capacity = 0;
}

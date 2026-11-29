/* AI-authored admission tests; no v2 execution. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <bender-native-v2.h>
extern uint64_t bender_native_v2_candidate(BenderFuncDef *);
extern int bender_native_v2_admitted(BenderFuncDef *, uint64_t);
extern uint64_t bender_native_v2_attached(BenderFuncDef *);
extern void bender_native_v2_def_freed(BenderFuncDef *);
extern size_t bender_native_v2_attachment_count(void);
extern void bender_collect_minor(void);
static uint32_t executor(BenderNativeInvocationV2 *i, BenderNativeExitV2 *e) {
    (void)i; (void)e; return 1;
}
static uint32_t words[2] = {JOP_RETURN_NIL, JOP_RETURN_NIL};
static uint64_t region = 1, capture;
static BenderNativePollSiteV2 sites[3];
static BenderNativeCodeV2 valid(void) {
    BenderNativeCodeV2 n;
    memset(&n, 0, sizeof(n));
    n.abi = 2; n.size = sizeof(n); n.capabilities = 9; n.execute = executor;
    n.words = words; n.length = 1; n.slotcount = 2;
    n.region_mask = &region; n.known_capture_mask = &capture; n.region_mask_words = 1;
    return n;
}
static void rejected(BenderNativeCodeV2 n) {
    uint64_t id = 99;
    assert(bender_native_registry_add_v2(&n, &id) == 2 && !id);
}
#define BAD(field, value) do { BenderNativeCodeV2 m = valid(); m.field = value; rejected(m); } while (0)
int main(void) {
    assert(bender_native_v2_attachment_count() == 0);
    bender_init();
    assert(bender_native_v2_attachment_count() == 0);
    uint64_t first, second, p;
    BenderNativeCodeV2 n = valid();
    /* The old 2a header gate read offset 12 as reserved, rejecting any
     * nonzero count. Marker 2 never promised environment support. */
    assert(bender_native_v2_registration_abi() == 2);
    assert(offsetof(BenderNativeCodeV2, environments_length) == 12);
    assert(!bender_native_registry_add_v2(&n, &first) && first);
    BenderFuncDef d;
    memset(&d, 0, sizeof(d));
    d.bytecode = words; d.bytecode_length = 1; d.slotcount = 2;
    assert(bender_native_v2_candidate(&d) == first);
    assert(bender_native_v2_admitted(&d, first));
    d.environments_length = 1;
    assert(!bender_native_v2_admitted(&d, first));
    d.environments_length = 0;
    BenderFunction f;
    memset(&f, 0, sizeof(f)); f.def = &d;
    uint64_t direct;
    assert(!bender_native_register_v2(&f, &n, &direct) && direct != first);
    assert(bender_native_v2_attached(&d) == direct);
    d.native_code = (const BenderNativeCode *)&n;
    assert(bender_native_register_v2(&f, &n, &p) == BENDER_NATIVE_V2_CONFLICT && !p);
    assert(d.native_code == (const BenderNativeCode *)&n);
    d.native_code = NULL;
    bender_native_v2_def_freed(&d);
    assert(!bender_native_v2_attached(&d));
    assert(bender_native_v2_candidate(&d) == first); /* direct not lazy */
    d.slotcount = 1;
    assert(bender_native_register_v2(&f, &n, &p) == 2 && !p);
    d.slotcount = 2;
    /* All referenced arrays and scalar descriptor fields are caller-owned. */
    words[0] = JOP_NOOP; region = 0; n.length = 0; n.execute = NULL;
    uint32_t live = JOP_RETURN_NIL;
    d.bytecode = &live;
    assert(bender_native_v2_candidate(&d) == first);
    words[0] = JOP_RETURN_NIL; region = 1;
    n = valid();
    assert(!bender_native_registry_add_v2(&n, &second) && second != first);
    assert(!bender_native_v2_candidate(&d)); /* duplicates are ambiguous */
    BenderNativePrivateSpecV2 s = {2, sizeof(s), 8, 0, first, executor};
    assert(!bender_native_private_register_v2(&s, &p) && p != first);
    s.capabilities = 9; p = 9;
    assert(bender_native_private_register_v2(&s, &p) == 2 && !p);
    s.capabilities = 8; s.descriptor_id = UINT64_MAX;
    assert(bender_native_private_register_v2(&s, &p) == 2);
    BAD(abi, 1); BAD(size, 0); BAD(environments_length, 257);
    BAD(capabilities, 0); BAD(capabilities, 17); BAD(execute, NULL);
    BAD(words, NULL); BAD(length, 0); BAD(length, 1048577);
    BAD(slotcount, 0); BAD(slotcount, 65536);
    BAD(arity, -1); BAD(arity, 65536); BAD(min_arity, -1); BAD(min_arity, 1);
    BAD(max_arity, -1); BAD(max_arity, 65536); BAD(flags, -1);
    BAD(constants_length, -1); BAD(constants_length, 1048577);
    BAD(constants_length, 1); BAD(region_mask_words, 0);
    BAD(region_mask, NULL); BAD(known_capture_mask, NULL);
    BAD(shift_boundary_contract, 3); BAD(poll_sites_length, 4);
    BAD(poll_sites_length, 1);
    region = 2; rejected(valid()); region = 1;
    capture = 2; rejected(valid()); capture = 0;
    BenderNativeConstant c = {BENDER_BOOLEAN, 2};
    n = valid(); n.constants = &c; n.constants_length = 1; rejected(n);
    c.type = BENDER_NIL; c.number = 1; rejected(n);
    c.type = BENDER_NATIVE_OPAQUE; rejected(n);
    c.type = BENDER_STRING; c.number = 0; rejected(n);
    words[0] = JOP_LOAD_UPVALUE; rejected(valid());
    n = valid(); n.length = 2; n.environments_length = 1;
    assert(!bender_native_registry_add_v2(&n, &p));
    words[0] |= 1u << 16; rejected(n);
    words[0] = JOP_RETURN_NIL; n = valid(); n.environments_length = 256;
    assert(!bender_native_registry_add_v2(&n, &p));
    d.environments_length = 256;
    assert(bender_native_v2_admitted(&d, p));
    d.environments_length = 255; assert(!bender_native_v2_admitted(&d, p));
    d.environments_length = -1; assert(!bender_native_v2_admitted(&d, p));
    d.environments_length = 0;
    n.environments_length = 0; /* immutable record retains 256 */
    assert(!bender_native_v2_admitted(&d, p));
    words[0] = JOP_SET_UPVALUE; rejected(valid());
    words[0] = JOP_RESUME; rejected(valid());
    /* Every predicate checked by registering a verified two-word body. */
    words[1] = JOP_RETURN_NIL;
    sites[0] = (BenderNativePollSiteV2){0, 2, 0};
    n = valid(); n.length = 2; n.poll_sites = sites; n.poll_sites_length = 1;
    words[0] = JOP_JUMP; /* self-loop: offset zero charges */
    assert(!bender_native_registry_add_v2(&n, &p));
    words[0] = JOP_JUMP | (1u << 8); rejected(n); /* forward does not */
    words[0] = JOP_TAILCALL; sites[0].kind = 1;
    assert(!bender_native_registry_add_v2(&n, &p));
    words[0] = JOP_CALL_1;
    assert(!bender_native_registry_add_v2(&n, &p));
    sites[0].kind = 2; rejected(n);
    sites[0].kind = 4; rejected(n);
    sites[0].kind = 1; sites[0].pc = 2; rejected(n);
    sites[0].pc = 0; sites[0].reserved = 1; rejected(n);
    sites[0].reserved = 0; sites[1] = sites[0]; n.poll_sites_length = 2; rejected(n);
    words[0] = 255; n = valid(); rejected(n); /* structural mutation */
    words[0] = JOP_RETURN | (255u << 8); rejected(n); /* verifier bounds */
    assert(bender_native_register_v2(NULL, &n, &p) == 2 && !p);
    /* A normal function root, not the weak attachment, retains the def. */
    n = valid(); words[0] = JOP_RETURN_NIL;
    BenderFuncDef *heapdef = bender_funcdef_alloc();
    heapdef->bytecode = bender_malloc(sizeof(uint32_t));
    heapdef->bytecode[0] = JOP_RETURN_NIL;
    heapdef->bytecode_length = 1; heapdef->slotcount = 2; heapdef->max_arity = 0;
    BenderFunction *heapfun = bender_thunk(heapdef);
    Bender root = bender_wrap_function(heapfun);
    bender_gcroot(root);
    assert(!bender_native_register_v2(heapfun, &n, &p));
    assert(bender_native_v2_attachment_count() == 1);
    bender_collect_minor();
    bender_collect();
    assert(bender_native_v2_attachment_count() == 1);
    assert(bender_native_v2_attached(heapdef) == p);
    heapdef->environments_length = 1;
    assert(!bender_native_v2_attached(heapdef));
    heapdef->environments_length = 0;
    assert(!bender_native_register_v2(heapfun, &n, &p));
    assert(bender_native_v2_attached(heapdef) == p);
    bender_gcunroot(root);
    bender_collect_minor();
    bender_collect();
    bender_collect(); /* Drain any quarantine before checking destruction. */
    /* Count sidecars without ever examining a possibly freed definition. */
    assert(bender_native_v2_attachment_count() == 0);

    /* Full teardown removes even a rooted attachment. Fast-exit teardown is
     * intentionally excluded: it does not destroy the heap. */
    heapdef = bender_funcdef_alloc();
    heapdef->bytecode = bender_malloc(sizeof(uint32_t));
    heapdef->bytecode[0] = JOP_RETURN_NIL;
    heapdef->bytecode_length = 1; heapdef->slotcount = 2; heapdef->max_arity = 0;
    heapfun = bender_thunk(heapdef);
    root = bender_wrap_function(heapfun);
    bender_gcroot(root);
    assert(!bender_native_register_v2(heapfun, &n, &p));
    assert(bender_native_v2_attachment_count() == 1);
    bender_deinit();
    assert(bender_native_v2_attachment_count() == 0);
    bender_init();
    assert(bender_native_v2_attachment_count() == 0);
    bender_deinit();
    puts("native registration v2: ok");
    return 0;
}

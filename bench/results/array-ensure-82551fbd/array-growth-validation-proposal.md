# AI-authored array growth safety prerequisite: reproduced, pre-edit proposal

## State and scope

Fresh worktree /Users/pankajdoharey/Development/Projects/janet/tmp/array-growth-0b5e07ba, branch fix/array-growth-0b5e07ba, base0b5e07ba41b1fc7f068efc1e12e3424b236bb499. Working tree production/tests unchanged. No coallocation/native changes. Old N1/testg3a/evidence untouched. This correctness prerequisite is NOT optimization completion.

## Observed original-source contract hazard

Current source C0 isolated generator produced original amalgamation SHA0c1eee8f777601c15c07d184131dffe8f67c4dbeade727d9aa3e8175739289a5, source array.c defbacf70e2577dbad10241ec9f721a5edd92b62ecba9ced246c790d970ff948, util.c1e5ce38257ea4288ff72116ab69396782b5af59d4d1a3af452737d741a93e2d7. Exact generation manifest tmp/array-growth-original/provenance.json. Probe tmp/array-growth-probe-v2.c SHA97949328b8d6d3eaa4d0d90ede5149ef550770d2338c7f993e1ea8d614303dd0; binary bc401f64a571f1e5e6304ac7a51717079bbbaf8d9ade675bc5c066060741b4b2.

Compile: cc -std=c99 -O1 -g -ffp-contract=off -Isrc/include -Isrc/conf -Isrc/core -DARRAY_AMALGAMATION=\"<absolute original bender.c>\" tmp/array-growth-probe-v2.c -lm -lpthread -ldl -o tmp/array-growth-probe-v2. Separate execution with BENDER_NO_PROFILE1/BENDER_LANES0 privatecache, --require-valid exited1 as required failing-first. Logs tmp/array-growth-probe-v2.{out,err,exit} retained. Earlier exploratory probe source/output retained separately; v2 labels invalid-growth cases correctly, not merely unsigned byte comparison.

Hook intercepts ONLY watched nonNULL array payload, records requested bytes, longjmps BEFORE libc/array mutation. Watched hook disarmed before any collect/cleanup. Each root survives full GC after escape; data/count/capacity/flags/content/pressure remain exactly unchanged BECAUSE no allocator/mutation occurred. No unsafe resize, giant allocation or out-of-bounds access executed. No claim of ordinary allocator failure atomicity or platform realloc0 behavior; platform observation unnecessary.

Observed host ABI sizeof(Bender)8,size_t8. Starting count=capacity1,value71:

| Public C API AND array/ensure binding | request | growth | attempted resize bytes |
|---|---:|---:|---:|
|actual resize|2|0|0|
|actual resize|2|-1|18446744073709551600|
|actual resize|2|INT32_MIN|0|
|valid control|2|1|16|
|valid control|2|2|32|

Both paths reached watched allocator for all3invalid cases:6logical invalid resize requests, failing contract assertion. growth0 and INT_MIN produced undersized0; growth-1 produced unsigned huge request from negative target. No such allocations actually called libc. Saturation control requestINT32_MAX,growth2 attempted17179869176bytes, safely intercepted (targetINT32_MAX). Sufficient-capacity no-op confirmed for request1/growth0,-1,INT_MIN and direct-C request0/growth0,request-1/growthINT_MIN; allocator calls0, allstate unchanged.

## Caller/documentation compatibility

Header bender_array_ensure public declaration has no extra growth specification. array/ensure docs array.c238..243 promise enough backing and nochange if sufficient; wrapper currently rejects requested<1 before ensure but accepts any integer growth. Preserve that wrapper behavior. Every repository C caller except wrapper uses literal1or2: setcount1,push2,publicpush2,concat2/2,insert2,valueput2/2,VMscratch1,inventory1. No repository .ben invalid-growth dependency found (suite-array only6,2). External C clients unknown; sufficient-capacity no-op retained even invalid growth/nonpositive request. Constructor negative capacity remains reachable; do not add broad header validation/new constructor policy.

array_allocate already checks negative count and SIZE_MAX/element_size for malloc. Ensure does not call it and bypasses byte check; no need to redesign generic helper.

## Exact proposed production diff (NOT applied)

Only src/core/array.c ensure implementation and docs; optional local header API comment stating same policy. No signature/ABI change.

```c
void bender_array_ensure(BenderArray *array, int32_t capacity, int32_t growth) {
    Bender *newData;
    Bender *old = array->data;
    if (capacity <= array->capacity) return;
    if (capacity < 1) bender_panic("expected positive integer capacity");
    if (growth < 1) bender_panic("expected positive integer growth");
    int64_t new_capacity = ((int64_t) capacity) * growth;
    if (new_capacity > INT32_MAX) new_capacity = INT32_MAX;
    if (new_capacity < capacity || new_capacity < array->count ||
            (uint64_t) new_capacity > SIZE_MAX / sizeof(Bender)) {
        bender_panic("array capacity overflow");
    }
    capacity = (int32_t) new_capacity;
    newData = bender_realloc(old, (size_t) capacity * sizeof(Bender));
    if (NULL == newData) {
        BENDER_OUT_OF_MEMORY;
    }
    bender_vm.next_collection +=
        (size_t) ((int64_t) capacity - array->capacity) * sizeof(Bender);
    array->data = newData;
    array->capacity = capacity;
}
```

Validation follows existing early return. Positive error distinct from existing fatal OOM. Product of2positive int32 operands fits int64 before upper saturation. Target explicitly>=requested/count. SIZE_MAX check before size multiplication. Widened pressure delta avoids signed overflow from negative oldcapacity (e.g. array_new(INT_MIN),ensure1,1). Success-only publication unchanged; no broad generic helper or header verifier. size_t pressure accumulator itself remains existing global accounting semantics, not rewritten here. On32-bit, targetbytecheck may reject before a huge allocator request; on64-bit INT32_MAX*sizeof(Bender) fits, so saturation control is watched without allocation.

Doc text replace "capacity and growth must be integers" paragraph with: "capacity and growth must be integers. capacity must be positive. If the backing capacity is already enough, then there is no change (growth is ignored). Otherwise growth must be positive, and backing memory will be reallocated so that there is enough space. Returns arr." Existing wrapper requested<1 rejection unchanged. Header comment describes C no-op first and actual-resize positivity/overflow error.

## Proposed tests BEFORE patch, retained failing-first

1. C actual source/amalgamation harness with watched allocator, real bender_try/restore for validation panics, rejection0/-1/INT_MIN direct and publicbinding before allocator, identical array fields/flags/elements/pressure/shadowroot counts. Callback sentinel stored in array: no tostring/hash/length callbacks during success/error; rooted posterror collect preserves contents. No-op requests preserve legacy behavior including nonpositive direct-C requests, invalidgrowth ignored only sufficient.
2. Real small successful growth1/2 verifies exact positive sizes/capacity, count/content unchanged, usable laterpush/GC. Negative constructor capacity then request1/growth1 checks widened pressure delta without arithmetic UB; no constructorpolicy change.
3. Saturation(INT32_MAX,2) watched before allocator; valid larger-than-count backing request only asserted, never allocated. ABI-dependent byte overflow: if SIZE_MAX/sizeof(Bender)<INT32_MAX, ensure saturated target errors before allocator; otherwise explicitly record byteoverflow branch not dynamically reachable on host64bit. Optional actual32bit build only if existing toolchain available; no spoofed sizeof or claims.
4. Controlled allocatorNULL with test-only BENDER_OUT_OF_MEMORY escape validates allocation-failure atomicity before publication (separate from normal fatalOOM behavior); no zero realloc. Full original error path not weakened. Snapshots include pressure and flags.
5. .ben suite-array additions: preserve return identity/content, assert invalidgrowth errors on actualresize, no-op growth invalid accepted, wrapper request<=0 still errors, validgrowth1/2; try callbackbody counter once and GC afterward. Existing fullcompile/GC/lane gates later according to parent authorization.

Production edits await parent independent bounded review/authorization after this observed failure/proposal. No extra array ownership/coallocation/native scope implied.

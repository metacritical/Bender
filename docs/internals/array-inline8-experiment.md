# AI-authored experimental VM n8 array payload coallocation

Interim backing-allocation experiment, not object elimination, escape analysis or completion of the Goose mission. Each inline birth still creates one GC array object. Feature absent by default; no native emitter/ABI/opcode/serialized flag change.

## Opt-in and compatibility boundary

Compile with `-DBENDER_EXPERIMENTAL_ARRAY_INLINE8`, then start each VM with `BENDER_ARRAY_INLINE8=1` (exact1 only). Per-VM birth setting initialized on every bender_init; other values/off/missing disable new inline births. Existing inline objects remain owned even after births disabled. Default compiled-out code neither reserves nor interprets upper array custom flag0x10000.

Compiled-in mode is explicitly limited to 64-bit pointer ABIs, actual Bender alignment<=8, and statically proved slab header/page/32-byte class-stride alignment. Tail-offset proof remains separate; unsupported builds reject at compile time, default compiled-out builds unaffected. Compiled-in mode reserves gc.flags bit0x10000 for array types generally (including weak arrays), while only strong VM n8 arrays can be born inline, and permits borrowed in-object data. Unreviewed extensions that directly free/realloc/adopt/replace array.data or overwrite gc.flags are NOT compatible. Use runtime APIs; data pointer alone is not GC root. Existing buildconfig does not certify this experimental ownership contract. Runtime births-off does not restore extension compatibility for live inline objects.

## Narrow birth and ownership

Only ordinary VM JOP_MAKE_ARRAY with exactly8pending values and both controls creates private BenderArrayInline8(header+8Bender values). Actualsizeof/offsetof/alignment checked, existing bender_gcalloc(type,size) used with strict/type flags preserved. Pending values remain on source fiber stack until existing postconstruction stackreset/GC boundary. Public array_n/new/weak, unmarshal and MAKE_SCRATCH_TUPLE fallback classic.

Flagged actual growth validates integrated size/target contract, mallocs external storage (never reallocs interior tail), copies count, then publishes aftersuccess and clears bit. First spill charges FULLexternalbytes; tail remains reserved in GCobject. Later externalgrowth classicdeltaaccounting. OOM leaves olddata/capacity/flag/count/content/resizepressureunchanged beforefatal path.

Nonempty inline trim only lowers logicalcapacity=count, leaves data/flag. Empty trim clearsdata/capacity/bit withoutfree. Clear retainscapacity/data/ownership. Deinit skips only flaggedpayloadfree; wholeobject slabclass release unchanged. No pointeradjacencyownership inference. GC traversal followsdata/count unchanged, existing barriers/strict rules still required. Marshal transmitscount/values/weakness, never ownershipbit; decoded arrays classic.

## Verification and measurement boundaries

Focused testfirst lifecycle/initreinit/worker/parked/rawslots/compileofflegacybit/publicscratchunmarshalexclusions/spillOOM/fullcharge/selfconcatjoin/cycles/recycle checks plus relevant existing GC/strict/native tests precede independent frozen implementation review. No broad fullgatesuntilreviewACK.

Lane tests establish value/cycle parity; local C marshal tests directly prove classic destination flag normalization. Worker-thread C test directly proves independent VM birth initialization, NOT lane receiver flag normalization (not directly observed). Measurements use current unchanged library suite69 (not historical135birth corpus)/decrypt400/scattered33 inputs/nativeOFF, actualeligible8successes/backingmallocreallocfreecounts+requestedbytes/spills/GCbirths+requestedbytes/disposableactualcollectorentrycounters/slabsizeclasses/samplepages+livebytes/peakRSS. Sampling isn't exact peak slab residency; RSS platformunits recorded. Instrumentation disposable generated-source only, not productionauthority/profilerframework. No instrumentedtiming/speedclaim. Report increased GCpressure, collections, slab/RSS and payloadrequest reductions separately. Potential earlier16419/19273 is not realized benefit; GCobjects eliminatedZERO.

Later materialization/captures/destinationpassing/deopt/BCE/topcaching remain pending. No default-on/import usefulness claim established by design alone.

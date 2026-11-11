# AI-authored inline8 first milestone: controls/layout/lifecycle/seams

Fresh branch experiment/array-inline8-ea6ac3f2, baseea6ac3f2c3237655da55992025266c0f6bbcecd0. Decision reviewed; arrayensure safety prerequisite integrated. No production changes yet. This is backing-payload coallocation only: GC objects eliminatedZERO, no escape-analysis/object-elimination/nativeABI/opcode/marshalflag change.

## Controls and C compatibility

Compile opt-in `-DBENDER_EXPERIMENTAL_ARRAY_INLINE8` (absent default; no Makefile default change). No generic feature framework or buildconfig compatibility claim. Private definition in existing internal util.h under this macro: `BENDER_ARRAY_FLAG_INLINE8 0x10000u`. Compile-disabled code neither defines/reserves nor reads this bit, preserving upper16custom arrayflags. Compiled-in reserves this bit for strong array data ownership even with runtime births disabled. Public struct offsets unchanged but compiled-in extension contract NOT transparently compatible: no direct free/realloc/adopt/replace of array.data or overwrite of gc.flags; raw payload pointer not a GCroot; use existing APIs. Explicit experimental documentation and conditional public-header comment disclose this, no hidden ABI certification.

Conditional internal BenderVM field `int array_inline8` initialized EVERY bender_init from env BENDER_ARRAY_INLINE8 only exactstring"1" enables; missing/0/other off. Per-VM/thread state, no getenv in hot opcode. Existing internal tests may set0to disablebirths while objectslive. Lifecycle code compile-gated but NOT birth-state gated: live inline objects remain owned after birthdisable. Existing strict/lane startup initializes eachVM, no global sharedbirthswitch.

## Private layout and VM-only birth

array.c private `struct BenderArrayInline8 { BenderArray array; Bender values[8]; };` sizeof includes actualpadding/alignment. C99 static assertions via typedef lengths verify offsetof(array)==0, valuesoffset>=sizeofarray, valuesalignment suitable for Bender using offsetof alignmentprobe, fullsizeof>=offset+8sizeofBender. Print hostsizes/slabclass in evidence; don't hardcode8bytevalues/96bytes.

Internal `bender_array_vm8(const Bender *elements)` allocates exactlysizeofstruct with existing bender_gcalloc(BENDER_MEMORY_ARRAY,...), keeps allocator initialized GC type/strictflags via OR ownershipbit, initializes count/capacity8 and data=privatevalues, memcpy8values. No allocation/poll between stackrootread and copy; existing VM pending arguments root allvalues until postconstruction vm_checkgc_pcnext. Only JOP_MAKE_ARRAY `count==8 && bender_vm.array_inline8` calls it. Public array_n/new/weak, unmarshal and MAKE_SCRATCH_TUPLE fallback remain unchangedclassic. Internal declaration no public API/symbol guarantee, no optimization based on names/fingerprints.

## Ownership transitions

- ensure retains integrated validation/earlynoop. Flagged actualspill: malloccheckedtargetbytes, onNULL existingfatalOOM beforepublication; copycountvalues then publishpointer/capacity, clearflag; FULLnewexternalbytes charged (tail remainsreservedGCobject). Classic path retains realloc+deltaaccounting. Never realloc/freeinlinepointer, never inferownership fromadjacency. Headerflags otherbits preserved.
- trim flagged nonempty: logicalcapacity=count, data/flag unchanged, noallocation. Empty: dataNULL/capacity0clearflag; do notfreeinterior. clear unchangedcount0/capacitydataflagretained. Subsequentgrow aftertrim may spill even if physicaltailhasroom, simpleexplicitcontract.
- GCdeinit arraycase: if compileenabled+flag skip ONLY payloadfree; wholeobject release unchanged uses slabpage.class_index or ordinaryfree, not currentheadercapacity. Weak/publicclassic custombit preserved in compileoff control. No newregistry/sideallocator.
- selfconcat/join existing pointerequality guard ensurescapacity BEFORE reloading indexedview; tests cover firstspill and subsequentexternalgrowth. GC marking followsdata/count unchanged; strict flags and existing barriers remain mandatory.

## Test-first seams

Actual VM asm fixture generates n8 via PUSH3/PUSH3/PUSH2/MAKE_ARRAY; sizes0/7/8/9exclude; scratchsameargs fallbackclassic. Testcompileoff/runtimeoff/on/initreinit/disablelive, publicconstructors/unmarshalcycleclassic, allocatorguard disallows interiorfree/realloc and injects firstspillOOMatomicity, payloadflags/type/strict/headeroffset, growtrimclear/recycle/selfconcatjoin/cycles/GCowner0/strict/lane/debugquantumnativeparity. No native emitter edits. Freeze focusednormal/fatalASanUBSan before independentlyreviewed fullgates.

## Bounded measurement only after freeze

Reuse fixed unchanged CLIcompletion from PhaseAcensus, controls library/decrypt400/scattered33/nativeOFF/seed/inputsame. Disposable instrumentation of generated exactsource (not runtimeauthority): actualJOPMAKE_ARRAYsuccess/count8/birthinline counts, actualarrayGCbirths and requestedGCbytes, backingmalloc/realloc/free requestcounts/bytes, firstspills, existing work_gc counters, slabstatus/sizes/occupancy/pagebytes, peakRSS. Counters scopedsingleVM/boundedoutput, recorddrops ifusing sitecensus. Backing reduction must be actualrequests, not potential16419/19273; GCbirthcountnoteliminated. Increased GCpressure/slab/RSS retainednegative. No instrumentedtimings/speedupclaim/performanceCartesian/framework/userworkloadrewrite.

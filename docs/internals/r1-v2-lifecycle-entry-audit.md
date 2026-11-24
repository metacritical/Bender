# R1 v2: FuncDef lifecycle and native-entry audit

AI-authored read-only source audit of historical source snapshot `b85c30a37560bec2bc4fc5b79e8de888b9f4c0c4`. No build or runtime test was performed. The only intended filesystem change was this report. The inventory is bound to that snapshot, not later HEADs; public structures and APIs allow external C consumers to mutate or create objects beyond any repository inventory.

## Lifecycle, construction, copy and serialization

| File:symbol | Action and provenance implication |
|---|---|
| `src/core/bytecode.c:bender_funcdef_alloc` | GC-allocates and initializes def and native fields. Callers: `compile_funcdef.c:benderc_pop_funcdef`, `asm.c:bender_asm1`, `capi.c:bender_thunk_delay`, `corelib.c:bender_quick_asm` (bootstrap), `native_link.c:bender_native_link_install`. `bytecode.c:bender_thunk` creates a function pointing at an existing def, not a def copy. |
| `src/core/marsh.c:unmarshal_placeholder_def` | Independently GC-allocates and zeroes post-header fields; discarded cleanup placeholder, not executable. |
| `src/core/marsh.c:unmarshal_def_body` | Independently GC-allocates and initializes, reads words/fields; do not restore native pointer/provenance from serialized data. Failure can leave a GC-collectable partially initialized object. |
| `src/core/marsh.c:unmarshal_one_def` | Plain body or reference; code-cache REF resolves existing def, DEFINE may parse a new discarded body and retain existing def. Existing identity/provenance must not be reset on REF/redefine. |
| `src/core/marsh.c:marshal_one_def`, `marshal_def_body` | Serialize body, sharing references and optional code-cache DEFINE/REF; native pointer/proof is not serialized. `src/core/proc.c:bender_code_cache_emit`, `bender_code_cache_resolve`, `bender_code_cache_register` manage cache identities, not independent clones. |
| `src/core/native_link.c:bender_native_link_install` | `saved = *d`, `*o = *d` shallow copies, restores `o` GC header/profile ID, resets native fields on `o`; rewrites `d` as shim and clears native fields. Failure rolls back `*d = saved` and empties `o` owned pointers. New per-def fields need deliberate clone/reset and transactional rollback semantics. |
| `src/core/native_private.c:private_certify_words` | Stack-local zero-initialized projected def for comparison; not GC-owned, not a clone eligible for pointer-keyed provenance. |
| `src/core/gc_sweep.c:bender_deinit_block` | FUNCDEF case notifies profiler and frees child arrays/bytecode; GC subsequently reclaims allocation. Remove any external identity record here before reuse, including partially initialized defs. `gc_mark.c:bender_mark_funcdef` traces content; `gc_owner.c:bender_gc_pin_def_shared` supports shared ownership. |

## Bytecode and associated structural mutations

* Construction: `compile_funcdef.c:benderc_pop_funcdef`, `asm.c:bender_asm1`, `capi.c:bender_thunk_delay`, `corelib.c:bender_quick_asm`, `marsh.c:unmarshal_def_body` allocate/fill words. Compiler's buffer is subsequently copied; `bytecode_inline.c:bender_bytecode_inline_chunk` creates compiler output rather than editing the input def.
* Optimization: `bytecode_flow.c:bender_bytecode_dead_code`, `bender_bytecode_remove_noops` (including realloc), `bender_bytecode_jump_threading`; `bytecode_lvn.c:bender_bytecode_local_value_numbering`; `bytecode_movopt.c:bender_bytecode_movopt_basic_block` (called by `bender_bytecode_movopt_full`); `bytecode_optimize.c:bender_bytecode_remove_unused_closures_for_analysis`, `bender_bytecode_remove_unused_constants`, `bender_bytecode_compact_slots`, orchestrated by `bender_bytecode_optimize_for_analysis`/`bender_bytecode_optimize`. These also change structural metadata or operands. `compile_numeric.c:numeric_hint_apply` rewrites opcodes. Do not assume only bytecode words affect matching: constants, flags, arities, environments and symbol maps also matter.
* Post-construction: `debug.c:bender_debug_break` and `bender_debug_unbreak` toggle high opcode bit and call `bender_native_invalidate`; `ffi.c:bender_ffi_alias_install` rewrites via `bc` alias and clears native fields; `native_link.c:bender_native_link_install` replaces body and fields, with rollback. `BenderFuncDef` and its bytecode are public C data, so arbitrary embedder mutation cannot be intercepted by these hooks; parked edits are rechecked at VM resume, and callers must honor invalidation contract during execution.
* `native_registry.c:bender_native_invalidate` increments VM validation and code-mutation epochs; `bender_native_registry_add` also increments both after publication. `vm.c:run_vm` increments validation epoch on resume; `vm.c:bender_native_alias_after_call` increments it following callback/GC. Epoch invalidation is not the same as revoking an explicit registration. Debug break/unbreak must not accidentally permanently erase an explicit trust decision unless policy explicitly requires it.

## Native pointer assignments and gates

* Initialization/null: `bytecode.c:bender_funcdef_alloc`, `marsh.c:unmarshal_def_body`, zeroing `unmarshal_placeholder_def`; `native_link.c:bender_native_link_install` clears both original clone and shim; `ffi.c:bender_ffi_alias_install` clears rewritten def. `native_registry.c:bender_native_register` first clears the pointer even when registration fails, then installs `n` on successful match; successful explicit state must be installed only on success, and failure must clear previous provenance. `native_registry.c:bender_native_try_attach` records generation then leaves an existing pointer untouched, otherwise installs unique registry descriptor on success. `native_registry.c:bender_native_revalidate` changes proof fields, not pointer; it clears inline epoch on failure. Public/test direct writes are possible; see appended search inventory and public ABI caveat.
* Ordinary interpreter entry: `vm.c:vm_native` macro, reached from `vm_next` and `run_vm` resume, tests region, proof pointer/VM epoch, and enters `bender_native_trampoline`; absent descriptor triggers `bender_native_try_attach` once per registry generation. Debug stepping bypasses resume native entry.
* Chain: `vm.c:native_call_enter_impl` (public wrappers `bender_native_call_enter` and captured variant) checks callee descriptor, region and cached proof before pushing frame. `vm.c:bender_native_trampoline` dispatches executor, handles frame/return, then independently re-gates each new frame after GC. `native_private.c:bender_native_private_call` uses the ordinary call-enter; `bender_native_private_dispatch` can invoke private executor in trampoline after `private_frame` checks. Check both caller and callee when policy differs by origin.
* Known: `native_known_call.c:bender_native_known_call_enter` may lazy attach, checks generation-cached `bender_native_unique_lookup` even when explicitly registered, validates and delegates to ordinary/captured call-enter. Caller captured-site proof also uses cache. No assumption that uniqueness is explicit-registration provenance.
* Inline: `vm.c:bender_native_inline_ok` and `native_inline.c:bender_native_inline_nested_ok` directly authorize generated inline bodies based on descriptor identity and cached code epoch, potentially without `bender_native_revalidate` on cache hit. Linked alias shim is separate `native_inline.c:bender_native_linked_shim_ok`, not descriptor execution. Generated executors perform their own guarded inline execution.
* Resume and native chain cache hits mean a provenance check only inside `bender_native_revalidate` is insufficient. Put a common policy predicate at every authority boundary, or make fast-path cached verdict explicitly carry and validate provenance, including inline and private paths. Fail closed on missing/mismatched record and preserve explicitly authorized API behavior.

## Hook design constraints (recommendations, not implementation)

1. Per-def provenance tied to descriptor identity is naturally lifetime-scoped; initialize in **all three** allocation paths and deliberately handle `native_link` whole-struct copy/rollback. An external map requires synchronized lifetime removal in `bender_deinit_block`, not a raw pointer-only immortal table (GC address reuse), and a design for shared defs/multiple VMs. Avoid stack-local projected defs and unrooted site caches.
2. Set explicit origin atomically with successful `bender_native_register`; clear it on its initial pointer clear/failure and destructive shim rewrites. Set registry origin only on successful unique attach; existing-pointer early return must preserve origin. Record descriptor identity to reject direct replacement. If public raw writes are supported, pointer identity alone cannot detect clearing and reassigning the identical pointer; a public-ABI contract or additional mechanism is needed.
3. Do not serialize explicit authorization into a new unmarshal def; cached REF retains existing identity. Preserve provenance across temporary breakpoint toggles and revalidation failures unless deliberately revoking it; separately revalidate structure. Handle native-link rollback transactionally.
4. A per-VM epoch is not a global identity or multi-VM revocation mechanism. Shared defs, cross-thread registration, ownership and synchronization need explicit policy; require no use-after-free, no stale proof on descriptor change, and no calls into foreign/dead VM state. Structural validation must still account for unannounced public writes and the existing documented invalidation contract.

## Exact checked-in registration/attachment call-site search

The following mechanical listing excludes archived `docs/` evidence and Markdown but includes tests, generators and study programs. Generated `tools/callgraph-executors.ben` emits further C call sites. Declarations and definitions are included to make the search reproducible; line numbers refer to HEAD.

```text
src/include/bender.h:1369:BENDER_API int bender_native_register(BenderFunction *, const BenderNativeCode *);
src/include/bender.h:1548:BENDER_API int bender_native_try_attach(BenderFuncDef *d);
test/native-accumulation-workload.c:21: assert(bender_native_register(function,extra?&nx_901_code:&nx_900_code));
test/native-tail.c:53:    if (entry != ts) assert(bender_native_register(ts, &NX_CODE(tail_step)));
test/native-tail.c:150:    assert(!bender_native_register(ts, &NX_CODE(tail_step)));
test/native-tail.c:151:    assert(!bender_native_register(fn_coord, &NX_CODE(coord)));
test/native-tail.c:157:    assert(bender_native_register(fn_coord, &NX_CODE(coord)));
test/native-tail.c:158:    assert(bender_native_register(fn_lerp2, &NX_CODE(lerp2)));
test/native-tail.c:159:    assert(bender_native_register(fn_active, &NX_CODE(active)));
test/native-tail.c:160:    assert(bender_native_register(fn_px, &NX_CODE(px)));
test/native-tail.c:161:    assert(bender_native_register(fn_pair, &NX_CODE(pair)));
test/native-tail.c:162:    assert(bender_native_register(fn_rnd, &NX_CODE(rnd)));
test/native-tail.c:322:        assert(bender_native_register(ts, &NX_CODE(tail_step)));
src/core/native_registry.c:217:int bender_native_register(BenderFunction *f, const BenderNativeCode *n) {
src/core/native_registry.c:429:int bender_native_try_attach(BenderFuncDef *d) {
src/core/vm.c:451:            bender_native_try_attach(ndef_); \
src/core/native_known_call.c:59:        bender_native_try_attach(def);
study/bench-study-bender.c:134:            require(bender_native_register(functions[i], study_descriptors[i].code),
test/native-executor-mixed.c:86:        assert(bender_native_register(fn, code));
test/native-executor-mixed.c:163:        assert(!bender_native_register(boundary, &nx_2_code));
test/native-executor-mixed.c:167:        assert(!bender_native_try_attach(boundary->def));
test/native-executor-mixed.c:200:            assert(bender_native_register(buf, &nx_7_code));
test/native-executor-mixed.c:211:        assert(bender_native_register(buf, &nx_7_code));
test/native-executor-mixed.c:224:        assert(bender_native_register(boundary, &nx_2_code));
test/native-executor-mixed.c:244:        assert(bender_native_register(sum, &nx_10_code));
test/native-executor-mixed.c:251:        assert(bender_native_register(boundary, &nx_2_code));
test/native-executor-mixed.c:252:        assert(bender_native_register(buf, &nx_7_code));
test/native-executor-mixed.c:278:        assert(bender_native_register(boundary, &nx_2_code));
test/native-executor-mixed.c:309:        assert(bender_native_register(boundary, &nx_2_code));
test/native-executor-mixed.c:360:        assert(bender_native_register(tail, &nx_4_code));
test/native-executor-mixed.c:469:        assert(bender_native_register(later2, &nx_2_code));
tools/callgraph-executors.ben:443:      (buffer/push-string cout (string "case " id ": ok = bender_native_register(f, &nx_" id "_code); break;\n")))
test/native-private-call.c:156:        if (mode) assert(bender_native_register(functions[k],codes[k]));
test/native-private-call.c:270:    assert(!bender_native_register(functions[0],codes[0]));
test/native-private-call.c:273:    assert(!bender_native_register(functions[0],codes[0]));
test/native-private-call.c:275:    assert(bender_native_register(functions[0],codes[0]));
test/native-private-call.c:315:        if (mode) assert(bender_native_register(outer_function,&nx_604_code));
test/native-spec.c:42:        assert(bender_native_register(f_tick, &NX_CODE(tick)));
test/native-spec.c:43:        assert(bender_native_register(f_step, &NX_CODE(step)));
test/native-spec.c:44:        assert(bender_native_register(f_synced, &NX_CODE(synced)));
test/native-spec.c:45:        assert(bender_native_register(f_motion, &NX_CODE(motion)));
test/native-spec.c:118:    assert(!bender_native_register(f_step, &NX_CODE(step)));
test/native-spec.c:119:    assert(!bender_native_register(f_synced, &NX_CODE(synced)));
test/native-weighted-loop.c:63:    if (mode) assert(bender_native_register(functions[mode], codes[mode]));
test/native-weighted-loop.c:307:    assert(!bender_native_register(functions[2], &nx_200_code));
test/native-scalar-tail.c:81:    if (mode) assert(bender_native_register(targets[k],mode==1 ? loop_code[k] : tail_code[k]));
test/native-numeric-source.c:89:    assert(!bender_native_register(target, &nx_9000_code));
test/native-numeric-source.c:98:    assert(!bender_native_register(target, &nx_9000_code));
test/native-numeric-source.c:118:    if (mode) assert(bender_native_register(target, mode == 1 ? &nx_9001_code : &nx_9000_code));
test/native-weighted-measure.c:38:    if (!bender_native_register(fn,c)) abort();
test/native-op-cost-harness.h:97:    if (native) assert(bender_native_register(fn, code));
test/native-cfun-contained.c:32: uint64_t mask=2;BenderNativeCode code={0};code.execute=stale_execute;code.words=fn->def->bytecode;code.region_mask=&mask;code.length=3;code.slotcount=3;code.arity=code.min_arity=code.max_arity=3;code.flags=fn->def->flags;code.region_mask_words=1;code.shift_boundary_contract=1;assert(bender_native_register(fn,&code));
test/native-identity-key.c:81:    assert(!bender_native_register(get_sum, tg.code));
test/native-scalar-loop.c:94:    if (mode) assert(bender_native_register(targets[k],mode == 1 ? generic[k] : resident[k]));
test/native-scalar-loop.c:236:    assert(!bender_native_register(t,resident[0]));
test/native-scalar-loop.c:264:        assert(!bender_native_register(targets[k],resident[k]));
test/native-telemetry-counters.c:78:    assert(!bender_native_register(sum, code));
test/native-call-ladder.c:398:    assert(!bender_native_register(pred, tp.code));
test/native-inline.c:73:    if (native) assert(bender_native_register(caller, &NX_CODE(inline_sum)));
test/native-inline.c:126:    assert(!bender_native_register(caller, &NX_CODE(inline_sum)));
test/native-inline.c:127:    assert(!bender_native_register(fn_ease2, &NX_CODE(ease2)));
test/native-inline.c:134:    assert(bender_native_register(fn_ease2, &NX_CODE(ease2)));
test/native-inline.c:135:    assert(bender_native_register(fn_seg, &NX_CODE(seg)));
test/native-inline.c:142:    assert(bender_native_register(fn_s1, &NX_CODE(s1)));
test/native-inline.c:143:    assert(bender_native_register(fn_c1, &NX_CODE(s1)));
test/native-inline.c:196:    assert(bender_native_register(fn_ease2, &NX_CODE(ease2)));
test/native-tuple-dot.c:91:static void attach(int mode) { target->def->native_code = NULL; if (mode) assert(bender_native_register(target, codes[2 - mode])); }
test/native-captured-production.c:47:    assert(bender_native_register(native, &nx_1_code));
test/native-captured-production.c:58:    assert(bender_native_register(f1, &nx_1_code));
test/native-superops.c:87:    assert(!bender_native_register(keys, tk.code));
test/native-scalar-range.c:56:    if (mode) assert(bender_native_register(targets[k],descriptor(k,mode)));
test/native-field-hint.c:100:    assert(!bender_native_register(field_sum, tf.code));
test/native-deferred-fiber.c:20: assert(bender_native_register(function,&nx_801_code));bender_vm.quantum=1;bender_vm.quantum_inherit=ordinal;
test/native-deferred-fiber.c:22: assert(bender_native_register(function,&nx_821_code));bender_vm.quantum_inherit=ordinal;
test/native-deferred-fiber.c:31: bender_vm.quantum=0;assert(bender_native_register(function,&nx_801_code));assert(bender_continue(a,bender_wrap_nil(),&x)==BENDER_SIGNAL_OK);
test/native-deferred-fiber.c:32: assert(bender_native_register(function,&nx_821_code));assert(bender_continue(b,bender_wrap_nil(),&y)==BENDER_SIGNAL_OK);assert(equal(x,y)&&bender_unwrap_number(x)==50);
test/native-executor-forced-quantum.c:57:        assert(bender_native_register(fn, code));
test/native-executor-forced-quantum.c:68:        assert(bender_native_register(fn, code));
test/native-tuple-read.c:95:    if (mode) assert(bender_native_register(target, codes[mode - 1]));
test/c/test-compile-escape-report-native.c:71:    assert(bender_native_register(f, &C0_NATIVE_CODE));
test/c/test-compile-escape-report-native.c:74:    assert(!bender_native_register(f, &C0_NATIVE_CODE));
test/native-main-region.c:55: assert(!code.shift_boundary_contract);assert(!bender_native_matches(f->def,&code));assert(!bender_native_register(f,&code));
test/native-main-region.c:56: code.shift_boundary_contract=1;assert(bender_native_matches(f->def,&code));assert(bender_native_register(f,&code));f->def->native_code=NULL;f->def->native_verified=NULL;
test/native-main-region.c:154: assert(mainfn->def->bytecode_length==79);assert(bender_native_register(mainfn,&nx_2_code));assert(bender_native_register(callee,&nx_1_code));
test/native-executor.c:57:    assert(bender_native_register(fn, code));
test/native-executor.c:294:    assert(!bender_native_register(sum, &nx_10_code));
test/native-executor.c:328:    assert(!bender_native_register(lookup(env, "unsupported-loop"), &nx_10_code));
test/native-executor.c:431:    assert(!bender_native_register(fraction, &nx_14_code));
test/c/test-native-registry-matching.c:65:    assert(bender_native_register(&function, &first));
test/c/test-native-registry-matching.c:83:        assert(bender_native_register(&function, &first));
test/c/test-native-registry-matching.c:84:        assert(bender_native_try_attach(&def));
test/c/test-native-registry-matching.c:103:    assert(bender_native_register(&function, &first));
test/c/test-native-registry-matching.c:104:    assert(bender_native_try_attach(&def));
test/native-predicate-polls.c:76:    if (native) assert(bender_native_register(fn, code));
test/native-predicate-polls.c:164:    assert(!bender_native_register(direct, td.code));
test/native-puti.c:233:    assert(!bender_native_register(fill, tf.code));
test/native-scalar-write-tags.c:65:            if (m) assert(bender_native_register(targets[k],descriptor(k,m)));
test/native-diff-harness.h:92:    if (native) assert(bender_native_register(fn, code));
test/native-diff-harness.h:125:    if (native) assert(bender_native_register(fn, code));
test/c/test-native-length-differential.c:72:    assert(bender_native_register(f,&nx_206_code));
test/c/test-native-length-differential.c:96:    assert(bender_native_register(f,&nx_201_code));
test/c/test-native-length-differential.c:106:    assert(bender_native_register(f,&nx_201_code));
test/c/test-native-length-differential.c:142:        assert(bender_native_register(f,&nx_205_code));
test/c/test-native-length-differential.c:156:        assert(bender_native_register(f,&nx_205_code));
test/native-known-call.c:61: caller->def->native_code=code;assert(bender_native_register(caller,code));
test/native-known-call.c:73: assert(bender_native_register(caller,&nx_6_code));bender_vm.quantum=1;bender_vm.quantum_inherit=ordinal;
test/native-known-call.c:75: assert(bender_native_register(caller,&nx_106_code));bender_vm.quantum=1;bender_vm.quantum_inherit=ordinal;
test/native-known-call.c:115: bender_native_registry_add(&nx_201_code);assert(bender_native_register(loop,&nx_201_code));
test/native-known-call.c:116: assert(bender_native_register(caller,&nx_106_code));
test/native-known-call.c:145: bender_native_registry_add(&nx_1_code);assert(bender_native_register(leaf,&nx_1_code));
test/native-return-gc.c:99:        if (enabled) assert(bender_native_register(functions[k],codes[k]));
test/native-return-gc.c:238:        if (!functions[k]->def->native_code) (void)bender_native_try_attach(functions[k]->def);
test/native-known-call-workload.c:20: assert(bender_native_register(leaf,&nx_1_code));assert(bender_native_register(caller,&nx_6_code));
test/native-nanbox-inline.c:158:    assert(!bender_native_register(sum, ts.code));
bench/results/native-length-4bbc4cb6/n1-macrooff-counterpart.c:16: BenderFunction *f=fn(&nx_206_code);assert(!bender_native_register(f,&nx_206_code));assert(!f->def->native_code);
bench/results/native-length-4bbc4cb6/n1-macrooff-counterpart.c:21:  BenderFunction *loop=fn(&nx_205_code);assert(!bender_native_register(loop,&nx_205_code));
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68969:case 22: ok = bender_native_register(f, &nx_22_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68970:case 89: ok = bender_native_register(f, &nx_89_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68971:case 99: ok = bender_native_register(f, &nx_99_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68972:case 113: ok = bender_native_register(f, &nx_113_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68973:case 116: ok = bender_native_register(f, &nx_116_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68974:case 117: ok = bender_native_register(f, &nx_117_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68975:case 123: ok = bender_native_register(f, &nx_123_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68976:case 127: ok = bender_native_register(f, &nx_127_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68977:case 128: ok = bender_native_register(f, &nx_128_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68978:case 133: ok = bender_native_register(f, &nx_133_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68979:case 143: ok = bender_native_register(f, &nx_143_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68980:case 147: ok = bender_native_register(f, &nx_147_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68981:case 149: ok = bender_native_register(f, &nx_149_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68982:case 150: ok = bender_native_register(f, &nx_150_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68983:case 160: ok = bender_native_register(f, &nx_160_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68984:case 167: ok = bender_native_register(f, &nx_167_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68985:case 168: ok = bender_native_register(f, &nx_168_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68986:case 184: ok = bender_native_register(f, &nx_184_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68987:case 192: ok = bender_native_register(f, &nx_192_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68988:case 194: ok = bender_native_register(f, &nx_194_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68989:case 196: ok = bender_native_register(f, &nx_196_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68990:case 197: ok = bender_native_register(f, &nx_197_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68991:case 200: ok = bender_native_register(f, &nx_200_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68992:case 201: ok = bender_native_register(f, &nx_201_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68993:case 204: ok = bender_native_register(f, &nx_204_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68994:case 206: ok = bender_native_register(f, &nx_206_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68995:case 207: ok = bender_native_register(f, &nx_207_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68996:case 209: ok = bender_native_register(f, &nx_209_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68997:case 229: ok = bender_native_register(f, &nx_229_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68998:case 268: ok = bender_native_register(f, &nx_268_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:68999:case 269: ok = bender_native_register(f, &nx_269_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69000:case 270: ok = bender_native_register(f, &nx_270_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69001:case 275: ok = bender_native_register(f, &nx_275_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69002:case 280: ok = bender_native_register(f, &nx_280_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69003:case 290: ok = bender_native_register(f, &nx_290_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69004:case 291: ok = bender_native_register(f, &nx_291_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69005:case 294: ok = bender_native_register(f, &nx_294_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69006:case 295: ok = bender_native_register(f, &nx_295_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69007:case 296: ok = bender_native_register(f, &nx_296_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69008:case 297: ok = bender_native_register(f, &nx_297_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69009:case 373: ok = bender_native_register(f, &nx_373_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69010:case 376: ok = bender_native_register(f, &nx_376_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69011:case 378: ok = bender_native_register(f, &nx_378_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69012:case 404: ok = bender_native_register(f, &nx_404_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69013:case 408: ok = bender_native_register(f, &nx_408_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69014:case 409: ok = bender_native_register(f, &nx_409_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69015:case 411: ok = bender_native_register(f, &nx_411_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69016:case 412: ok = bender_native_register(f, &nx_412_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69017:case 417: ok = bender_native_register(f, &nx_417_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69018:case 441: ok = bender_native_register(f, &nx_441_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69019:case 447: ok = bender_native_register(f, &nx_447_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69020:case 461: ok = bender_native_register(f, &nx_461_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69021:case 462: ok = bender_native_register(f, &nx_462_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69022:case 477: ok = bender_native_register(f, &nx_477_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69023:case 487: ok = bender_native_register(f, &nx_487_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69024:case 490: ok = bender_native_register(f, &nx_490_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69025:case 493: ok = bender_native_register(f, &nx_493_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69026:case 494: ok = bender_native_register(f, &nx_494_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69027:case 495: ok = bender_native_register(f, &nx_495_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69028:case 503: ok = bender_native_register(f, &nx_503_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69029:case 504: ok = bender_native_register(f, &nx_504_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69030:case 509: ok = bender_native_register(f, &nx_509_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69031:case 549: ok = bender_native_register(f, &nx_549_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69032:case 565: ok = bender_native_register(f, &nx_565_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69033:case 566: ok = bender_native_register(f, &nx_566_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69034:case 574: ok = bender_native_register(f, &nx_574_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69035:case 593: ok = bender_native_register(f, &nx_593_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69036:case 621: ok = bender_native_register(f, &nx_621_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69037:case 657: ok = bender_native_register(f, &nx_657_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69038:case 660: ok = bender_native_register(f, &nx_660_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69039:case 661: ok = bender_native_register(f, &nx_661_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69040:case 662: ok = bender_native_register(f, &nx_662_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69041:case 922: ok = bender_native_register(f, &nx_922_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69042:case 983: ok = bender_native_register(f, &nx_983_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69043:case 1095: ok = bender_native_register(f, &nx_1095_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69044:case 1254: ok = bender_native_register(f, &nx_1254_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69045:case 1319: ok = bender_native_register(f, &nx_1319_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-build/generated-native/native.c:69046:case 1655: ok = bender_native_register(f, &nx_1655_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68969:case 22: ok = bender_native_register(f, &nx_22_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68970:case 89: ok = bender_native_register(f, &nx_89_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68971:case 99: ok = bender_native_register(f, &nx_99_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68972:case 113: ok = bender_native_register(f, &nx_113_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68973:case 116: ok = bender_native_register(f, &nx_116_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68974:case 117: ok = bender_native_register(f, &nx_117_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68975:case 123: ok = bender_native_register(f, &nx_123_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68976:case 127: ok = bender_native_register(f, &nx_127_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68977:case 128: ok = bender_native_register(f, &nx_128_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68978:case 133: ok = bender_native_register(f, &nx_133_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68979:case 143: ok = bender_native_register(f, &nx_143_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68980:case 147: ok = bender_native_register(f, &nx_147_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68981:case 149: ok = bender_native_register(f, &nx_149_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68982:case 150: ok = bender_native_register(f, &nx_150_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68983:case 160: ok = bender_native_register(f, &nx_160_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68984:case 167: ok = bender_native_register(f, &nx_167_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68985:case 168: ok = bender_native_register(f, &nx_168_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68986:case 184: ok = bender_native_register(f, &nx_184_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68987:case 192: ok = bender_native_register(f, &nx_192_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68988:case 194: ok = bender_native_register(f, &nx_194_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68989:case 196: ok = bender_native_register(f, &nx_196_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68990:case 197: ok = bender_native_register(f, &nx_197_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68991:case 200: ok = bender_native_register(f, &nx_200_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68992:case 201: ok = bender_native_register(f, &nx_201_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68993:case 204: ok = bender_native_register(f, &nx_204_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68994:case 206: ok = bender_native_register(f, &nx_206_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68995:case 207: ok = bender_native_register(f, &nx_207_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68996:case 209: ok = bender_native_register(f, &nx_209_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68997:case 229: ok = bender_native_register(f, &nx_229_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68998:case 268: ok = bender_native_register(f, &nx_268_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:68999:case 269: ok = bender_native_register(f, &nx_269_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69000:case 270: ok = bender_native_register(f, &nx_270_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69001:case 275: ok = bender_native_register(f, &nx_275_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69002:case 280: ok = bender_native_register(f, &nx_280_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69003:case 290: ok = bender_native_register(f, &nx_290_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69004:case 291: ok = bender_native_register(f, &nx_291_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69005:case 294: ok = bender_native_register(f, &nx_294_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69006:case 295: ok = bender_native_register(f, &nx_295_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69007:case 296: ok = bender_native_register(f, &nx_296_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69008:case 297: ok = bender_native_register(f, &nx_297_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69009:case 373: ok = bender_native_register(f, &nx_373_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69010:case 376: ok = bender_native_register(f, &nx_376_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69011:case 378: ok = bender_native_register(f, &nx_378_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69012:case 404: ok = bender_native_register(f, &nx_404_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69013:case 408: ok = bender_native_register(f, &nx_408_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69014:case 409: ok = bender_native_register(f, &nx_409_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69015:case 411: ok = bender_native_register(f, &nx_411_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69016:case 412: ok = bender_native_register(f, &nx_412_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69017:case 417: ok = bender_native_register(f, &nx_417_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69018:case 441: ok = bender_native_register(f, &nx_441_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69019:case 447: ok = bender_native_register(f, &nx_447_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69020:case 461: ok = bender_native_register(f, &nx_461_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69021:case 462: ok = bender_native_register(f, &nx_462_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69022:case 477: ok = bender_native_register(f, &nx_477_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69023:case 487: ok = bender_native_register(f, &nx_487_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69024:case 490: ok = bender_native_register(f, &nx_490_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69025:case 493: ok = bender_native_register(f, &nx_493_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69026:case 494: ok = bender_native_register(f, &nx_494_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69027:case 495: ok = bender_native_register(f, &nx_495_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69028:case 503: ok = bender_native_register(f, &nx_503_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69029:case 504: ok = bender_native_register(f, &nx_504_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69030:case 509: ok = bender_native_register(f, &nx_509_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69031:case 549: ok = bender_native_register(f, &nx_549_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69032:case 565: ok = bender_native_register(f, &nx_565_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69033:case 566: ok = bender_native_register(f, &nx_566_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69034:case 574: ok = bender_native_register(f, &nx_574_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69035:case 593: ok = bender_native_register(f, &nx_593_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69036:case 621: ok = bender_native_register(f, &nx_621_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69037:case 657: ok = bender_native_register(f, &nx_657_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69038:case 660: ok = bender_native_register(f, &nx_660_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69039:case 661: ok = bender_native_register(f, &nx_661_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69040:case 662: ok = bender_native_register(f, &nx_662_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69041:case 922: ok = bender_native_register(f, &nx_922_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69042:case 983: ok = bender_native_register(f, &nx_983_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69043:case 1095: ok = bender_native_register(f, &nx_1095_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69044:case 1254: ok = bender_native_register(f, &nx_1254_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69045:case 1319: ok = bender_native_register(f, &nx_1319_code); break;
bench/results/current-game-aot-pgo-66192cee/native-unprofiled-dce-build/generated-native/native.c:69046:case 1655: ok = bender_native_register(f, &nx_1655_code); break;

```

Reproduce: `rg -n 'bender_native_(register|try_attach)\s*\(' --glob '!*.md' --glob '!docs/**'`. Archived generated evidence under docs was deliberately excluded from the call-site appendix, not assumed to be runtime source.

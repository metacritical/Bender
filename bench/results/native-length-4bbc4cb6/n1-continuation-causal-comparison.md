# AI-authored bounded continuation selection comparison

No source changes or workload/profile recollection. N1 source4bbc4cb6; exact same failed captured profile, runtime CLI/ABI flags, fixture source and selection thresholds5 used for ONE pre-N1 emitter generation in isolated nested copy.

## Exact input provenance
- Pre-N1 emitter da512ad4 tools/loop-executor.ben SHA ba6070e7bcd1709875a6cbda1fcbdf890b57cd07c49a6995836d3da491898ba4.
- Current reviewed emitter cef4909514a07e35786194aa0a7a7d2fab7f15347ffd1c3bd9ff092f39e70e52.
- Captured profile.jdn SHA e851dfb0943bc4d66337d80cb50ff2c8ae5625cbd596e11866bee0fed05b6a79.
- Same built runtime CLI8566f853e445f83c8bc32d46cb59bcc7635dfe61e45b10b8f19c69a2853a7658 and archive1ff52ead90af8f8d578f6354e66a4c2cc33d662f074fd34663f276a05a2551d1; native build -O2 -g/Makefile native macro1, no runtime source difference from pre-N1.
- Baseline invocation uses tools/callgraph.ben fixture --profile <same profile> --emit-native-lib <baseline-generated>, BENDER_EXECUTOR_EDGE_MIN_CALLS=5/LEAF_MIN_CALLS=5. No --pgo run. Exit0.
- Inputs tmp/n1-gates-4bbc4cb6-v2/baseline-selection-inputs.sha256; stdout baseline-selection.log; generated baseline-generated/.

## Comparison
Both emitters produce IDENTICAL native-executors.txt (12 descriptors), native-names.txt empty, native-continuations.txt empty. All12region masks identical. Native C differs only for N1 guard emission where applicable, not descriptor/mask/edge selection. Same lambda-lifted arities/source identity conditions. Pre-N1 reproduces failure: not a LENGTH selection regression.

## Specific causal rejection
profile-source-matches? tools/callgraph.ben1250..1277 resolves relative recorded source against every ancestor and requires exactly1unique realpath. For BOTH entry fixture and imported native-continuation-chain.ben it resolves3paths:
1. /Users/pankajdoharey/Development/Projects/janet/test/fixtures/<fixture>
2. /Users/pankajdoharey/Development/Projects/janet/tmp/compiler-g3a-da512ad4/test/fixtures/<fixture>
3. /Users/pankajdoharey/Development/Projects/janet/tmp/compiler-g3a-da512ad4/tmp/n1-gates-4bbc4cb6-v2/native/test/fixtures/<fixture>

Therefore source identity false; profile-driven retention not applied; profile-index1773..1792 invalidates every affected named bucket. Continuation selector5654 ce is nil, so it never reaches unique-name/static-map gates. Real profile rows DO contain calls/edges; BENDER_NO_PROFILE suppression is disproved.

| caller→callee | IDs | recorded edge count | unique callee | selected executors | static cmap from emitted graph | rejecting gate |
|---|---|---:|---|---|---|---|
|chain1→chain2|10→8|10|yes8 (duplicate22 canonical8)|both selected|extern C/chain2 (unresolved in lifted real channel)|profile identity3hits → ce nil; cmap would also refuse|
|chain2→chain3|8→3|48|yes3 (duplicate21 canonical3)|both selected|calls8→3 after canonical redirect|profile identity3hits → ce nil|
|side-caller→side-callee|6→13|15|yes13 (duplicate23 canonical13)|both selected|extern C/side-callee|profile identity3hits → ce nil; cmap would also refuse|
|r3-caller→r3-callee|5→11|6|yes11 (duplicate24 canonical11)|both selected|extern C/r3-callee|profile identity3hits → ce nil; cmap would also refuse|
|panic1→panic2|9→12|profile row retained in captured file|yes12 (duplicate26 canonical12)|both selected|extern C/panic2|profile identity3hits → ce nil; cmap would also refuse|
|panic2→panic3|12→2|profile row retained in captured file|yes2 (duplicate25 canonical2)|both selected|calls12→2 after redirect|profile identity3hits → ce nil|
|alloc-caller→alloc-callee|0→1|10|yes1 (duplicate27 canonical1)|both selected|extern C/alloc-callee|profile identity3hits → ce nil; cmap would also refuse|

Observed lifted arities: chain1=1,chain2=2,chain3=1,side-caller=3,side-callee=2,r3-caller=4,r3-callee=3,panic1=4,panic2=3,panic3=2,alloc-caller=5,alloc-callee=4. These are existing profile-unretained lift contexts, not changed runtime ABI. Gate never selected edges under either emitter.

## Narrow remedy
Create FRESH committed-source native gate copy outside repository ancestry using supported system temporary directory; retain all nested-copy failure evidence. Before launch preflight profile-source identity algorithm and assert exactly1match for each profiled fixture (entry+import). Keep strict identity gate, original source/function names, thresholds, nonempty continuation assertion and stock test cases unchanged. Rebuild matching source runtime there (path-sensitive source identity/boot provenance); rerun affected native suite from beginning, not earlier green normal/N1/forcedquantum unnecessarily. No production or fixture fix needed; this is gate-copy topology invalidating conservative identity proof. Report corrected root/path proof to parent before launch.

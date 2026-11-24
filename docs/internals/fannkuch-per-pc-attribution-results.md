# Fannkuch N=10 per-PC attribution census

AI-authored scratch experiment under user direction. This is dynamic evidence for this one workload and artifact, not a correctness proof, complete VM census, or production optimization. HEAD `f5c784c9f56397c1ec41d2daaaf2269b7dc99c9e`; source was `git archive HEAD`, not the user's staged working tree. No production source was edited. Scratch root: `/private/tmp/fannkuch-pc.jH4IRqg0` (ephemeral). An initial command inadvertently ran `make` in the shared checkout before the isolated build; it may have changed ignored build outputs, not production sources. All reported artifacts below come from the subsequent isolated build.

## Construction and controls

```sh
D=$(mktemp -d /private/tmp/fannkuch-pc.XXXXXXXX)
git archive HEAD | tar -x -C "$D"
make -C "$D" -j4 NATIVE_EXECUTORS=1 > "$D/build.log" 2>&1
BENDER_NATIVE_EXECUTORS=1 BENDER_TOOLS="$D/tools" "$D/build/bender" --aot "$D/bench/benchmarksgame/fannkuch.ben" --native -o "$D/control" > "$D/aot.log" 2>&1
# Agent-authored instrumentation script retained as $D/instrument.py:
cp "$D/control-native/native.c" "$D/instrumented.c"
python3 "$D/instrument.py" "$D/instrumented.c"
cc -O2 -fwrapv -fno-math-errno -fno-trapping-math -ffp-contract=off -w -DBENDER_AOT_NATIVE_INIT -I "$D/build" -I "$D/src/include" "$D/control.c" "$D/instrumented.c" "$D/build/libbender.a" -lm -lpthread -o "$D/census"
BENDER_NO_PROFILE=1 /usr/bin/time -p "$D/control" --work-profile "$D/control.json" 10 > "$D/control.out" 2> "$D/control.err"
BENDER_NO_PROFILE=1 /usr/bin/time -p "$D/census" --work-profile "$D/census.json" 10 > "$D/census.out" 2> "$D/census.err"
cmp "$D/control.out" "$D/census.out"
```

Control is unmodified generated code, but its ordinary work telemetry remains enabled; “no instrumentation” means no added per-PC probes, not telemetry-free. Census and control deterministic profile objects match; GC advisory requested bytes vary, so whole JSON files do not match. Output exactly `73196\nPfannkuchen(10) = 38\n`, SHA-256 `26f4debed9b9f8db7609e17f35756a3f72c1d85d40977a4377a1ef34ffc4d4c8`. `aot.log` reports executor IDs 1 and 2 and both runs report `native_init: available 2 frame executors`. Execution is independently established by nonzero function-specific counts and work profile: count-flips 5,108,732 entries / 968,341,407 ops; core 13,748,495 / 261,200,085. Total 1,229,541,492 native ops, 15,225,862 interpreted dispatches, 13,492,902 runtime VM exits, 3,628,801 generated boundary exits, zero chains. Registration availability alone would not establish execution.

SHA-256 artifacts (paths under scratch root):

| Artifact | SHA-256 |
|---|---|
| benchmark source | `eb1ba508dec95f6fdba7f3db3d7460472f11a8bb22396fe5fa612189129c06ab` |
| build/bender | `071d7ed15ba7c0f3918a139d456622ca3b79e21869d290c19c5e026db4b3c2a2` |
| build/libbender.a | `55ef4519ed6597159daa17e194f3ef37f087584d97367558d384d1ff7d36313e` |
| control.c | `e290e83140940a78c1044c634c7ac70e3f572271bfb11b6feca86be3cefec198` |
| control-native/native.c | `06c312f396025a44e877fabb2e86d1c99f726a0a878cf24c74d3452f0749b552` |
| control executable | `b088fa29712142811a5cb7071d2f49d5eccafb9e002c647664ad97d29283df5a` |
| instrument.py | `26c6da898608cbf0bf2db2f626ced0d53b16e5620ff8cdb9eb67081a2f1be460` |
| instrumented.c | `ab7129bc48f72c1cdc2c147dea93eafbdadb5c23d06d48ac2d966fa73de699ea` |
| census executable | `1eed5c23a00ac0c3004de4f130e711a58b21571642f0581c0d792fc7932992aa` |

## Definitions and limitations

Each label hit counts arrival at a generated executor PC, including repeated re-entry after a poll; it is not retired bytecodes, interpreter counts, CPU instructions, nor time. Exit counts count executions of generated `NX_EXIT` attributed to the currently executing label; boundary is its `NX_BOUNDARY` subset. Poll counts are explicit generated `bender_native_poll(1)` invocations; they exclude polling inside other runtime functions. Read counts are calls to the generic `bender_native_container_call_fast` helper, not inline indexed array reads. Write counts are attempts of `NX_ARRAY_PUT`, not guaranteed successful stores. Counts are non-atomic per-process counters appropriate only for this observed single-thread execution; no overflow checking. The label census excludes interpreter dispatch and runtime internal paths; it is not an exact all-tier retirement census. Array inline fast-path success is inferred from generated branch structure and matching workload/profile, not separately measured with a success counter. No samples were acquired. One control wall time 3.61 s and one census wall time 4.00 s (~11% slower) are noisy, different builds and insufficient for a calibrated overhead or performance comparison. No per-PC time conclusions follow.

## Findings and decision

Core PC18 PUSH2, PC19 LDU and PC20 CALL each have 3,628,800 arrivals. PC20 has exactly 3,628,800 generated exits and zero `NX_BOUNDARY` calls: these bare exits are not counted in the boundary metric. Core PC21 has 3,628,800 arrivals. Count-flips PC26 has 3,628,800 boundary exits, consistent with returns, not caller CALL exits; native return handling can consume a return boundary without an interpreted return. Core PC28 has 9,864,101 bare exits; inspect its actual generated call ladder before assigning a semantic cause. Zero reported call chains precludes attributing these observed calls to the known-call chaining path.

Count-flips reads at PCs 4/9/16/17/24 visit 36,288,000 / 3,647,041 / 57,996,463 / 57,705,790 / 22,169,434 respectively, with zero generic-container-helper attempts at every PC. The generated callable-container ladder includes a guarded inline array read before that helper, so a proposal to eliminate *generic helper calls* at those sites is not supported. Count-flips array-put helper attempts at PCs 5/18/19 are 36,288,000 / 57,996,463 / 57,996,463. Count-flips polling at PC4 and PC7 alone executes 36,288,000 and 36,469,934 times, respectively; poll calls do not equal poll-triggered exits, and repeated visits can reflect resumption.

Priority next: a bounded semantic proof and controlled scratch ablation of the general PUSH2–LDU–CALL continuation, preserving live binding, argument state, registration/epoch, PC re-entry, polling, exceptions and GC; the previous design's incomplete selector is not ship-safe. The direct observed boundary frequency supports investigating it, but cannot establish speedup. Also investigate guarded inline array-path and boxed-storage costs separately with actual success counters and paired measurements; do not prioritize generic-container-helper removal based on this workload. No production change is authorized by this census.

## Full generated-label census

Columns: ID (1 count-flips, 2 core), PC, label hits, generated exits, boundary subset, explicit polls, generic container helper attempts, array-put helper attempts. Zeros included for reached labels; unreached labels omitted. Raw stderr is `$D/census.err`.

| ID | PC | Hits | Exits | Boundary | Polls | Generic reads | Array puts |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | 0 | 3628800 | 0 | 0 | 0 | 0 | 0 |
| 1 | 1 | 3628800 | 0 | 0 | 0 | 0 | 0 |
| 1 | 2 | 39916800 | 0 | 0 | 0 | 0 | 0 |
| 1 | 3 | 39916800 | 0 | 0 | 0 | 0 | 0 |
| 1 | 4 | 36288000 | 183160 | 0 | 36288000 | 0 | 0 |
| 1 | 5 | 36288000 | 0 | 0 | 0 | 0 | 36288000 |
| 1 | 6 | 36288000 | 0 | 0 | 0 | 0 | 0 |
| 1 | 7 | 36469934 | 181934 | 0 | 36469934 | 0 | 0 |
| 1 | 8 | 3628800 | 0 | 0 | 0 | 0 | 0 |
| 1 | 9 | 3647041 | 18241 | 0 | 3647041 | 0 | 0 |
| 1 | 10 | 25798234 | 0 | 0 | 0 | 0 | 0 |
| 1 | 11 | 25798234 | 0 | 0 | 0 | 0 | 0 |
| 1 | 12 | 22169434 | 0 | 0 | 0 | 0 | 0 |
| 1 | 13 | 22169434 | 0 | 0 | 0 | 0 | 0 |
| 1 | 14 | 80165897 | 0 | 0 | 0 | 0 | 0 |
| 1 | 15 | 80165897 | 0 | 0 | 0 | 0 | 0 |
| 1 | 16 | 57996463 | 290673 | 0 | 57996463 | 0 | 0 |
| 1 | 17 | 57705790 | 291148 | 0 | 57705790 | 0 | 0 |
| 1 | 18 | 57996463 | 0 | 0 | 0 | 0 | 57996463 |
| 1 | 19 | 57996463 | 0 | 0 | 0 | 0 | 57996463 |
| 1 | 20 | 57996463 | 0 | 0 | 0 | 0 | 0 |
| 1 | 21 | 57996463 | 0 | 0 | 0 | 0 | 0 |
| 1 | 22 | 58288342 | 291879 | 0 | 58288342 | 0 | 0 |
| 1 | 23 | 22169434 | 0 | 0 | 0 | 0 | 0 |
| 1 | 24 | 22169434 | 111447 | 0 | 22169434 | 0 | 0 |
| 1 | 25 | 22057987 | 111450 | 0 | 22057987 | 0 | 0 |
| 1 | 26 | 3628800 | 3628800 | 3628800 | 0 | 0 | 0 |
| 2 | 0 | 1 | 0 | 0 | 0 | 0 | 0 |
| 2 | 1 | 11 | 0 | 0 | 0 | 0 | 0 |
| 2 | 2 | 11 | 0 | 0 | 0 | 0 | 0 |
| 2 | 3 | 10 | 0 | 0 | 0 | 0 | 10 |
| 2 | 4 | 10 | 0 | 0 | 0 | 0 | 0 |
| 2 | 5 | 10 | 0 | 0 | 10 | 0 | 0 |
| 2 | 6 | 1 | 0 | 0 | 0 | 0 | 0 |
| 2 | 7 | 1 | 0 | 0 | 0 | 0 | 0 |
| 2 | 8 | 1 | 0 | 0 | 0 | 0 | 0 |
| 2 | 9 | 1 | 0 | 0 | 0 | 0 | 0 |
| 2 | 10 | 1 | 0 | 0 | 0 | 0 | 0 |
| 2 | 11 | 3628801 | 0 | 0 | 0 | 0 | 0 |
| 2 | 12 | 6235301 | 0 | 0 | 0 | 0 | 0 |
| 2 | 13 | 6235301 | 0 | 0 | 0 | 0 | 0 |
| 2 | 14 | 2606501 | 0 | 0 | 0 | 0 | 0 |
| 2 | 15 | 2606501 | 0 | 0 | 0 | 0 | 2606501 |
| 2 | 16 | 2606501 | 0 | 0 | 0 | 0 | 0 |
| 2 | 17 | 2619506 | 13005 | 0 | 2619506 | 0 | 0 |
| 2 | 18 | 3628800 | 0 | 0 | 0 | 0 | 0 |
| 2 | 19 | 3628800 | 0 | 0 | 0 | 0 | 0 |
| 2 | 20 | 3628800 | 3628800 | 0 | 0 | 0 | 0 |
| 2 | 21 | 3628800 | 0 | 0 | 0 | 0 | 0 |
| 2 | 22 | 3628800 | 0 | 0 | 0 | 0 | 0 |
| 2 | 23 | 28 | 0 | 0 | 0 | 0 | 0 |
| 2 | 24 | 3628800 | 0 | 0 | 0 | 0 | 0 |
| 2 | 25 | 3628800 | 0 | 0 | 0 | 0 | 0 |
| 2 | 26 | 3628800 | 0 | 0 | 0 | 0 | 0 |
| 2 | 27 | 9864101 | 0 | 0 | 0 | 0 | 0 |
| 2 | 28 | 9864101 | 9864101 | 0 | 0 | 0 | 0 |
| 2 | 29 | 9864101 | 0 | 0 | 0 | 0 | 0 |
| 2 | 30 | 6235301 | 0 | 0 | 0 | 0 | 0 |
| 2 | 31 | 6235301 | 0 | 0 | 0 | 0 | 0 |
| 2 | 32 | 6235301 | 0 | 0 | 0 | 0 | 0 |
| 2 | 33 | 1 | 0 | 0 | 0 | 0 | 1 |
| 2 | 34 | 1 | 0 | 0 | 0 | 0 | 0 |
| 2 | 35 | 1 | 0 | 0 | 0 | 0 | 0 |
| 2 | 36 | 1 | 0 | 0 | 1 | 0 | 0 |
| 2 | 37 | 6266745 | 31445 | 0 | 6266745 | 0 | 0 |
| 2 | 38 | 6235300 | 0 | 0 | 0 | 0 | 0 |
| 2 | 39 | 16099390 | 0 | 0 | 0 | 0 | 0 |
| 2 | 40 | 16099390 | 0 | 0 | 0 | 0 | 0 |
| 2 | 41 | 9864090 | 0 | 0 | 0 | 0 | 0 |
| 2 | 42 | 9864090 | 49195 | 0 | 9864090 | 0 | 0 |
| 2 | 43 | 9864090 | 0 | 0 | 0 | 0 | 9864090 |
| 2 | 44 | 9864090 | 0 | 0 | 0 | 0 | 0 |
| 2 | 45 | 9864090 | 49570 | 0 | 9864090 | 0 | 0 |
| 2 | 46 | 6235300 | 0 | 0 | 0 | 0 | 6235300 |
| 2 | 47 | 6235300 | 31666 | 0 | 6235300 | 0 | 0 |
| 2 | 48 | 6203634 | 0 | 0 | 0 | 0 | 0 |
| 2 | 49 | 6203634 | 0 | 0 | 0 | 0 | 6203634 |
| 2 | 50 | 6203634 | 31276 | 0 | 6203634 | 0 | 0 |
| 2 | 51 | 6235300 | 0 | 0 | 0 | 0 | 0 |
| 2 | 52 | 6235300 | 0 | 0 | 0 | 0 | 0 |
| 2 | 53 | 3628799 | 0 | 0 | 0 | 0 | 0 |
| 2 | 54 | 3646995 | 18196 | 0 | 3646995 | 0 | 0 |
| 2 | 55 | 2606501 | 0 | 0 | 0 | 0 | 0 |
| 2 | 56 | 2619705 | 13204 | 0 | 2619705 | 0 | 0 |
| 2 | 57 | 3628800 | 0 | 0 | 0 | 0 | 0 |
| 2 | 58 | 3628800 | 18036 | 0 | 3628800 | 0 | 0 |
| 2 | 59 | 1 | 1 | 1 | 0 | 0 | 0 |

# Measured numeric loop residency

**AI-authored; user-directed.** Preserve the current bytecode, dirty hint/opcode work, fallback/PC/poll semantics and prior S5 frozen NO-GO. No push or whole-objective completion.

## Completed bounded experiment
1. Selected a distinct exact nine-PC weighted reduction (`total += i*scale`) rather than repeating S5's general fixpoint/pending-poll experiment. New module tools/native-numeric-loop.ben, off by default, emit opt-in BENDER_NATIVE_NUMERIC_LOOP=1; four small executor hookups and installed-tools wiring.
2. Independent strong reviews approved fixed finite domain, separate multiply/add, FLT_EVAL_METHOD0 gate, exact all-slot materialization at interrupt7/return8, zero-trip root preservation, arbitraryPC generic entry and fallback.
3. Standalone direct+VM/control/resident final fixture passed budget1/2, portable, nointerrupt, qualified ASan+UBSan, plus nonnanbox portable. Includes parkedmutation/GC/methodonce/wrongtypes/PC+bits. Initial fixture hang due mistaken mixed-type LT error assumption was stopped/preserved and causally fixed, not hidden.
4. Actual source-bytecode witness, explicit same-executable descriptor selection, region activation100/edges100M/0fallbacks, deployed AOT output parity+active counters and measured executable disassembly verified. Resident continuing caller edge has8instructions, no ld/st; poll helper and prologue/exit still cost instructions/memory.
5. Fixed16paired AB/BA trial set,1excludedwarmup each,n1M/scale.25/100calls, no repeats or drops. Timed elapsed ratio .536396 [95% .533890,.538726], local1.864x; wholeprocess retired instruction ratio .358982 (~84.29->30.26 normalized periter, not purebody). Independent raw audit reproduced all values. Evidence /tmp/bender-weighted-measure-4NE9MdpF; docs numeric-loop-residency-results.md.
6. Default-off golden492cases byteidentical against HEAD passed.

## Integration blocker — resolved after user-authorized follow-up
The first full suite failed a cold-start refs>900 scheduling threshold (65/66); original /tmp/bender-weighted-full-native.log retained. Independent review established no ACK deadline guarantees that fraction. A reviewed test-only correction preserves cold result/install coverage and adds exact record conservation plus a separate post-ACK1000REF burst; no runtime change or threshold reduction. Focused73/73 and subsequent single serial full native suite+weighted matrix exited0:31423/31423 helper assertions and all5weighted modes. See numeric-loop-integration-plan.md for landing. No performance runs were repeated.

## Reporting boundaries
Local measured benefit is accepted for this exact scalar pattern only. No spectralnorm/SBCL/Rust/globalVM claim; no general loop inference or default-on rollout. Frozen S5 wall156 NO-GO untouched. Frozen pretrial generator hash differs after later Make rebuild; preserve original manifest and measured product hashes, do not reseal away history.
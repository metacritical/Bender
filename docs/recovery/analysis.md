# Analysis and idiomatic Bender

AI-authored recovery plan. Read the [design](../internals/static-analysis-design.md)
and [qualification rules](README.md). S1/S2 are diagnostics; the landed
S1 entry-cost hint cannot authorize a direct call. A static set describes
possible values; a profile describes observed values; only a valid proof
or a live guard authorizes a narrower operation. Unknown widens to TOP.
Do not interpret an unfinished fixed point as an empty set of callers.

## S1

**Validate targets.** On `cluster2/s1-validation` at `b8cdd9f3a`, read
`docs/internals/sa-cfa-validation.md`. `tools/sa-cfa.ben` now widens opaque
callbacks, redefinitions and unfinished convergence. The suite passed
88/88, including a chain of 70 calls. Full tests, VM-inline and goldens
passed on this branch. The `native-executor` fixture lost 27 gained
edges (29→2); three focused emission comparisons were byte-identical.

```sh
make -j2 NATIVE_EXECUTORS=1 </dev/null
BENDER_TOOLS="$PWD/tools" BENDER_NO_PROFILE=1 ./build/bender --no-jit test/suite-sa-cfa.ben </dev/null
BENDER_TOOLS="$PWD/tools" BENDER_NO_PROFILE=1 BENDER_SA_REPORT=2 \
  ./build/bender --no-jit tools/callgraph.ben test/fixtures/sa-cfa-branch-join.ben </dev/null
```

**Writer follow-up.** The combined `583e03b40` inherited a lost result:
the `loop` macro returns nil even with a valued `break`. `75e8dd963` saves
the nearest writer before breaking. The new `reused-callee` oracle failed
twice at the parent (93/95), then passed (95/95) alongside 260 type and
31 facts assertions. `native-executor` went from 2 to 23 gained reports.
The six other historical labels represented stale registers or container
calls; see `git show 18ed91bec:docs/internals/sa-cfa-validation.md`.

**Do not integrate `75e8dd963` alone.** A nested `install` can replace
the caller's local callback using `setu`. A dominating local `clo` is
then stale, even without a branch. The VM calls the replacement; the
unguarded scan reported the previous closure. With only one initial
local writer even `baa58271b` and `583e03b40` missed the replacement.
This matters for Tier-B entry cost, not direct-call authorization.
`18ed91bec` follows the lexical environment chain and includes the store
in both the cell and owner slot. It disables local refinement for that
slot. Direct, inherited and escaped setter tests now pass; AI-run results
were 128 CFA, 260 type and 31 facts checks. `native-executor` retains 23
gained, 70 singleton and 40 TOP sites. **Reject this revision too.**
An array or an overloaded addition can supply the first value of a
writable capture. A conditional setter installing a function then made
that function appear to be the sole callee. In one case this changed
Tier-B loop admission even though the VM printed `84 198` for the two paths.

`73b2a1474` widens the writable owner slot and cell before propagation.
Uncaptured joins still failed: overloaded `+` returned a closure on one
path (`42 99` across the two paths). This false singleton first appeared
between `baa58271b` and `583e03b40`. `2f6115629` tracks non-function
alternatives across copies and treats method results as unknown. Indexing
an array of functions is not an invocation of a stored function. The
AI-authored cases in `test/suite-sa-cfa.ben` passed (168 CFA, 260 type,
31 facts assertions; still 23 gained). **Independent review rejected
`2f6115629`** on two further ordinary-source probes, both printing `42 99`:

* `(eval '(setdyn :redef true))` bypasses the direct constant check.
  Define a handler, capture it, assign it to a reused callee slot, then
  redefine it between calls. The saved nearest writer newly publishes
  the first binding as a singleton at `3:3`. The CLI compiles successive
  forms, whereas the analysis sees one unit.
* In `(defn candidate [flag & args] (var cb args) (when flag (set cb
  (fn modeled [i] 99))) (cb 0))`, pass `42` with both flag values.
  Missing the implicit rest tuple leaves only `modeled` at `1:5`.
  This also fails at `583e03b40`. Seed implicit arguments before propagation.

**Branch-only correction.** `7714aba76` seeds optional nil, tuple rest
and keyword rest in both slots and capture cells. Known reflective core
values, including aliases, suppress singleton publication across the image.
`3870b04cd` allows only a direct local closure or self-call proof when
the sole reflective use is a leaf returning the length of `curenv`.
The two probes above independently reproduced the old gains and now
report no gains; the VM still prints `42 99`. AI-run checks passed
251 CFA, 260 types and 31 facts assertions. Compare
`git show 3870b04cd:docs/internals/sa-cfa-validation.md`.

The cost is substantial: `native-executor` now has **110 TOP, zero
singletons, zero gains** in three rounds. The fixture can invoke values
from environment lookups. Do not restore the earlier 23 gains by treating
those lookups as passive. Investigate provenance for untouched lexical
cells, reflection hidden behind opaque code, CLI macro replacement and
the separate walk map before relying on this candidate for entry cost.

**Independent review rejected `3870b04cd`.** A harmless environment
length read does not rule out another core wrapper modifying bindings.
The following CLI probe prints `99`; S1 instead claims `local`. The
equivalent non-tail call followed by 16 increments prints `115`, but
the false target causes `native-entry-admit/worth` to drop the entry bit.

```clojure
(defn env-size [] (length (curenv)))
(assert (> (env-size) 0))
(defmacro choose-callee [] ~(fn local [i] 42))
(import* "review-mock" :prefix "" :loader
  (fn [_ _] @{'choose-callee @{:macro true :value (fn [] ~'[99])}}))
(defn candidate [] (def cb (choose-callee)) (cb 0))
(printf "%j" (candidate))
```

Also exercise `--no-jit -d` with `handler` redefined from a function
to `@[99]` between two calls. Direct `eval` can correctly set S1 TOP
but still leak a walk-only target through `vm-call-targets`. Test the
actual cost consumer, including an unnamed direct call.

**AI-authored follow-up staged at `898c31ef6`.** `339ab43ac` stops
feeding both walk and S1 definite-call hints into generic Tier-B entry
admission. The active-eval mask expands from `0x1` to `0x3f8f` with
the same result (`105`). `ab6c22097` covers loader aliases and repeated
destructured bindings. `7ab6bd7ca` regenerates 13 linalg masks (+182
entry bits; no other generated changes). These form `91c245a11`.
Review found a second round of CLI counterexamples: `upscope`, the
second `&` in `[& &]`, an `import*` identity in a tuple, and bracket
data mistaken for a declaration. `b3baad452` follows binding syntax,
limits the indexed constant scan to 16,384 visits and depth 32 and
widens opaque or exhausted cases to TOP. See its `test/suite-sa-cfa.ben`.
The staged tree passed 318 CFA, 260 type and 31 fact checks with
`--no-jit`, GC, heap and old-holder verification using the `583e03b40`
runtime. It still gives 110 TOP and no gains on `native-executor`.
Measure stable-callee and panel costs before integrating.

**AI-authored linked-cost correction `d45824f92`.** The core linalg
generator uses actual loaded functions, unlike generic compilation.
`linalg-native-roots/call-maps` walks original words backwards through
unique predecessors to exact function constants. Only the linked generator
passes this evidence to `emit-executors` for entry costing. A parameter,
another closure sharing a name, and a jump bypassing the load all fail
the new `test/native-entry-admit-test.ben` controls. Generic admission
still uses an empty map, including for the active-eval case above.
Regeneration from 241 live roots produced 84 executors, byte-identical
to `119249253:src/core/linalg_native_gen.c` (SHA-256
`813f2366ca2c74ea1b50b00d6f190ede9932ae78a3ebea9f9dc571a0efd3d40d`).
All 182 extra bits across 13 masks disappeared. Independent Sol review
confirmed the additional cost input can only clear bits. Freshness, identity,
entry cost, CFA 555/555 and linalg 430/430 passed at `-O0`. Compare
the generic stable-callee case separately; the linked result alone cannot
justify restoring walk-derived targets.

**AI-authored CLI and macro follow-up.** `29c9db2ef` (`6fb7aa505` staged)
visits top-scope expressions inside initializers and operands and bounds
immutable struct inspection, including prototypes. Plain `{:x 1}` no
longer discards an unrelated lexical singleton. Raw syntax alone misses
a macro that expands to an `upscope` rebind. `bb65acd38` (`d8a16302a`
staged) retains existing head expansions before `do` splicing and checks
only matching destructuring defaults. The staged diagnostics passed
412 CFA, 260 type and 31 fact assertions with the verified `583e03b40`
runtime. Keep S1 diagnostic-only. For `ambient-macro-rebind` in
`test/suite-sa-cfa.ben`, change the invocation to
`(def ignored (replace-handler))` or `(upscope (replace-handler))`.
At `d8a16302a` both still print `42 99` with `--no-jit -d` while
`BENDER_SA_REPORT=2` prints `sa-gained 2 5 def:1`. Widen when a nested
macro's effect cannot be proved without another expansion.

`6d117e3d1` (`bede25523` staged) tags retained expansions by position,
widens unresolved nested user macros, and handles missing/misaligned
records. The two examples above now report TOP. The staged tree passed
432 CFA, 260 type and 31 facts checks under verification. At that revision
independent AI review reproduced three more `42 99` false singletons.
Use `ambient-macro-rebind` with a callback that calls the handler on 99:
`(compwhen true (defrecord handler [value]))` (read `:value` on return);
a macro-built 64-bucket pattern with `:keys`, `:as` and an executable
`:or` default on `:as` whose iteration order changes on rebuild; and
`(keyword "keys\x00")`, which the compiler treats as `:keys`. Do not
infer compiler iteration order from a rehashed analysis form.

`c5ca4d24b` now reports TOP on all three. It checks stock binding and
scope macros by identity, considers all possibly applicable defaults
and widens ambiguous embedded-NUL markers. No macro is rerun. Unused
defaults and lexical controls retain their singletons. The AI-run CLI
probes printed `42 99`; CFA 447, types 260, facts 31 and destructuring
13 passed normally and under verification with the `583e03b40` runtime.
The earlier optimized `91c245a11` passed 542 byte-identical goldens vs
`583e03b40`, linalg freshness and identity (84 descriptors), entry cost,
VM-inline, GCC amalgamation and verified analysis. The focused golden
attempt at `c5ca4d24b` timed out. Repeat the full gate on the corrected tip.

**AI-run corrections after review.** `04c4f5b70` checks symbol heads before
interpreting special forms and quasiquote escapes. Embedded-NUL `def`,
`unquote` and `unquote` inside a matching default printed `42 99` but
reported only `old-target` at `c5ca4d24b`. All three widen at `04c4f5b70`;
462 CFA, 260 type, 31 fact and 13 destructuring checks passed normally and
verified. This is still **not** the final candidate. With `defn` rebound
to an ordinary function, its apparent body executes as an argument:
`(defn identity [] (upscope (def [handler] [@[99]]) 0))` can rebind
`handler` at the top level. Independent review reproduced a stale singleton.
`8185b346a` requires stock identity for declaration macros. The direct
case and a `defn-` matching-default case now widen; the stock control
keeps its singleton. CFA passed 480/480 normally and with GC/heap checks;
types 260/260 and facts 31/31 passed normally on the compatible runtime.
Include this change in the optimized, verifier, linalg, golden and panel
gates. A pass at `04c4f5b70` alone cannot qualify it.

The AI-run `8185b346a` follow-up passed all 784 assertions in each arena
with GC, heap and old-holder verification. `51c9b03ac` stages this on
`6e42db5c3`. `40eaca856` adds [entry-site selection](goose.md#9) and
passed CFA, types and facts on a fresh `-O0` build. `bc3f84e9f` includes
the later descriptor and rounding changes. Recheck that joint compiler;
independent review found two further stale singletons. The compiler
sorts dictionary constructor keys, whereas S1 used storage order. Put
`(upscope (def defn (fn [& args] nil)) 0)` at `:a` and the apparent
declaration with the `handler` write at `:b`. CLI `-d` prints `42 99`;
S1 still claims only `old-target`. A mutable constructor in a matching
`:or` default with `defn-` has the same problem. Regress both and verify
stock, quoted, scoped and unmatched-default controls.

**Constructor order.** `19f9d0721` sorts plain keys for evaluated
constructors, retaining storage order for quasiquote and destructuring.
Numeric keys 2 and 3 exercise the inverse storage order without depending
on a string hash seed. Both regressions now report TOP. Independent Sol
review confirmed that scoped, quoted and bounded cases still behave as
expected. The AI-run joint `4a9fc20e0` passed CFA 510/510, types 260/260
and facts 31/31 normally and in both verifier arenas.

**Same-file macro case.** Have a macro `template` return the
quoted constructor wrapped in `upscope`, then use `(template)` instead
of the literal in the ambient rebinding test. The CLI with `-d` prints
`42 99`, but S1 reported `sa-gained 2 5 def:1` and `top=0` on both
`bc3f84e9f` and `19f9d0721`. The recorded expansion had already rewritten
the inner `defn` to a `def` of an `fn`, hiding the eagerly evaluated
body after the earlier rebinding. `e2b2ad026` retains position-tagged head
expansions from `tools/aot-same-file-macros.ben` before the registration
pass rewrites nested operands. Both literal and escaped regressions now
report TOP; the stock-scope control retains its singleton. The AI-run
joint `0c72ba081` passed CFA 528/528, types 260/260, facts 31/31 and
destructuring 13/13 normally and in both verifier arenas, plus 66
plain/native same-file macro checks. The 100-second golden attempt
at `e2b2ad026` timed out. Require full goldens and independent review.
Do not rerun user macros or use this diagnostic as proof of a live callee.

**Independent review at `e2b2ad026`.** The previous constructor cases
were repaired, but these three checks still matter on the joint compiler:

```clojure
(var gate false)
(defmacro choose [] (if gate '(print (candidate new-target))
                            '(print (candidate old-target))))
(defn old-target [] 42)
(defn new-target [] 99)
(defn candidate [callback] (callback))
(set gate true)
(choose)
```

The sequential VM prints 99. Without `-d`, `BENDER_SA_REPORT=2` on
`tools/callgraph.ben` at `ce6fc41b5` still reported `sa-gained 2 0 def:1`
(`old-target`), `top=0`. Unknown macro state must widen rather than
authorize a stale singleton. A second source,
`(defmacro template [] '(compwhen (do (eprint "S1-EXPANSION") true) 0)) (template)`,
prints once in the VM but twice during registration. Count expansions,
not just resulting forms. Finally, a direct `sa-repeated-unit-binding?`
probe with 20,000 `:private` attributes in a single `def` returned false.
Charge declaration metadata against the same 16,384-visit budget.

`a24cdf4f9` repairs the three cases by marking copied mutable dependencies
unstable, reusing the compiler expansions and budgeting attributes. The
joint `7c0b5363c` passed CFA 555/555, types 260/260, facts 31/31 and
destructuring 13/13 normally and in both verifier arenas, plus 66 AOT
macro checks. Independent review found a new standalone oracle regression:

```clojure
(defn kernel ^long [^long x] (+ x 1))
(defmacro block [] '(do (defn kernel ^long [^long x] (+ x 2)) 0))
(block)
(printf "%j" (kernel 5))
```

The VM prints 6. Splicing the lexical `do` overwrites the outer entry in
`all-defn-forms`; `native.c` is unchanged, but `expected.txt` advances
each row by one. Require the original `-2, 0, 1, 2, 4` and compare the
actual compiled samples before integrating.
`ed3bd62c3` preserves the lexical block. Its `native.c` and `expected.txt`
matched `ce6fc41b5` byte for byte on the reproducer, and CFA 555/555
and plain/native AOT macro checks 66/66 passed. Joint staging `7b8b65da9`
combines the correction with the numeric return repair.

The AI-run joint staging passed eleven follow-ups: CFA 555/555, standalone
38/38 and rounding 37/37 normally and in verifier arenas 0 and 1, plus
callgraph 265/265 and plain/native macro checks 66/66. Independent Sol
review identified a different case: the lexical declaration is live.

```clojure
(defn outer ^long [^long x] (+ x 1))
(defmacro block [] '(do (defn kernel ^long [^long x] (+ x 2)) (print (kernel 5))))
(block)
(print (outer 5))
```

The VM prints 7 then 6. At `7b8b65da9` standalone generation stops with
`no form for kernel`. Keep the lexical block and exclude unowned standalone
oracles before resolving dependencies. Also check live name collisions.

AI-authored `72644c217` selects a unique source declaration before
resolving dependencies. The regression keeps a live lexical `kernel`
and a lexical `shadow` alongside a generated top-level `shadow`. The VM
prints 7, 8, 6, 15. Only the outer two definitions produce sample rows,
and the registration macro expands once. At joint `feac61d35`, all
13 focused runs passed: CFA 555/555, standalone 48/48, inferred rounding
46/46 and exact integer 43/43 normally and in verifier arenas 0 and 1,
plus callgraph 265/265. The runtime sources match `7b8b65da9`.
Repeat the expanded golden, full optimized and cost gates on the joint
tree; earlier receipts do not cover the new candidate selection.

Independent Sol review rejected source positions as identity. Macros can
assign identical source maps to unrelated bodies. The `map-collision`
fixture in `test/suite-native-standalone-samples.ben` printed one more
than the oracle on each row. A retained import and a quasiquoted live
declaration were also incorrectly excluded. AI-authored `464a33d8d`
records the root operand and exact child before pruning and publishes
the surviving path after compaction. Recording is local to the requesting
environment. At optimization levels 0, 1 and 2 the marshaled unit must
match ordinary analysis byte for byte. The compiler and amalgamation
passed GCC-16 syntax checks. Joint `ec5ed73ef` includes `c6901b44b`
and passed retention 96/96, standalone 63/63, rounding 47/47, exact
integer 43/43 and CFA 555/555 normally and in verifier arenas 0 and 1,
plus ordinary callgraph 265/265. The inline gate skipped at `-O0`.

Follow-up review cleared the C child tracking but identified another
oracle hazard. A user `when` macro inside the body can expand differently
from the driver's stock `when` during `eval`. A scalar imported libm
function was also refused by the restricted identity check. Reproduce
both with the `body-macro` and `imported-libm` fixtures; require the boxed
oracle to use the original bytecode without replaying source.

AI-authored `f874afedf` reproduces the two failures on `ec5ed73ef`,
then uses `asm` on the registered disassembly. It checks the original
words, constants (including signed zero and exact C function handles),
arity and environments after assembly. For a captured helper the factory
loads only proven earlier closures into their original slots. Declared
extern fallbacks and field intrinsics supply boxed callees even though
those bodies do not emit separately; omitting this step broke the
`physics` sample in `test/suite-callgraph.ben`. Never run the whole
unit to obtain an oracle. This check is independent of the stricter
inferred-integer fallback certificate. Joint `19b94df29` also contains
the linked-cost correction. Rebuild with `NATIVE_EXECUTORS=1` and run
`test/suite-native-standalone-samples.ben`, `test/suite-callgraph.ben`,
`test/suite-sa-cfa.ben`, the Tier-A focused checks, packaging and
expanded goldens before the full qualification panels.

**AI-authored boxed dependency corrections.** Independent Sol review
found that `f874afedf` silently substituted a same-named extern fallback
for a local closure. It also tried intrinsic bodies before their helpers
were available. Both failed on the parent. `f3e76e226` uses the local
bytecode and retries boxed callees, passing 84/84 standalone assertions
normally and in both verifier arenas. Do not use this intermediate
revision: even an immutable zero-argument sibling was missing from the
boxed graph if it had no standalone C entry.

`c2b796768` resolves owned immutable captures on demand with an explicit
work stack. It never promotes a dependency to a C entry. A chain of six
zero-argument helpers failed on the parent (87/88) and now passes.
The linked `adjust_c` counterexample deliberately prints −1.5, 1.5,
2.5, 3.5 from C while the VM oracle retains 4.5, 7.5, 8.5, 9.5.
The four-round C emission limit is separate. Sol cleared the change.
Standalone passed 89/89 normally and in verifier arenas 0 and 1.

Joint `820cc570e` on `164565163` passed the `-O0` build, linalg
freshness/identity and entry-cost checks, standalone 89/89, CFA 555/555,
rounding 47/47, exact integer 43/43, hinted export 96/96 and callgraph
265/265. Use the separate `bender-compiler-boxed-qualify` checkout for
optimized tests. The queued runs at `ce6fc41b5` and `72f871f4d` were
superseded before any build started; neither is a pass or failure.

**Expanded comparison, hold `820cc570e`.** The optimized build, focused
checks, two verifier arenas and GCC passed. Against `583e03b40` the
expanded golden log reports 247 mismatched cases, including 174 stdout
diffs and 111 diffs between two `gen/native.c` files (overlapping counts).
Five statuses changed: `cg-arrbad.native` gained emission; `hx-duplicate.native`,
`hx-profile-caller.native`, `hx-profile-ambiguous.prof-native` and
`hx-profile-wrong-line.prof-native` now report no emittable functions.
Audit those admission decisions and the remaining generated differences
before promotion. Raw receipt: `bender-compiler-boxed-qualify/build/qualify-820c/golden.log`.

`583e03b40` is a comparison point only: normal and GC/heap verifier runs
each passed 247 suites, 48 examples and 18 barrier mutants. VM-inline,
542 goldens, GCC-16 amalgamation and all 154 `BENDER_CORE_SOURCES`
passed. An earlier command named nonexistent `profile.c` and `native.c`;
use the Make variable. All 48 bench-size kernel pairs vs `baa58271b` and
44 check-size idiomatic pairs passed output checks. The only >3% increase
was VM LRU RSS (33,669,120 → 35,143,680 bytes, +4.38%); instructions
were +0.032%, all recorded collector counts matched, and `src/` was
identical. Five further matched bench-size LRU repeats passed. VM peak
RSS median −0.10% (range −5.60% to +1.56%), native −2.29% (−5.92% to
+4.86%); median instructions −0.003% and −0.001% respectively. The VM
increase did not recur. This does not qualify later mask changes.

All 44 full-size idiomatic panel pairs at `583e03b40` also matched
stdout SHA-256. Geometric mean changes (instructions / peak RSS) were
−0.0109% / +0.1345% native original, +0.0089% / +0.1144% native
idiomatic, −0.0030% / +0.4438% VM original and −0.0005% / +0.3271%
VM idiomatic. No increase exceeded 3%. These data predate the mask change.

Compare emitted files across the full fixture and workload sets.
Compare real CLI sequential compilation to whole-unit analysis. Exercise
aliased `setdyn`, indirect heap mutation, method overload dispatch, spreads
and changed module bindings. Augmented walk agreement alone is not a VM
oracle. Recover precision selectively with context-sensitive analysis at
hot, genuinely polymorphic sites; bound recursion and expose budget misses.
Require every witnessed target in the reported set, including pressure and
budget controls, before measuring effects on executor selection.

## S2

**Diagnostic integration.** `7998c1d08` on the master line includes the
S2 fixes from `5df8c4353` and the push-time correction below. The only
addition to the existing S1 module is `sa-open-parameters`, a query for
S2. Generation does not consult the new reports. The earlier `5df8c4353` extends
`a34e62850` with `31a84ad28` and `ab2db9c42`, selective copies of
`e17d7ef56` and `87dde08c2`. `tools/sa-types.ben`, `sa-literal-shapes.ben`,
`sa-cfa.ben` and `sa-facts.ben` model fresh field reads, callable
containers, missing keys, opaque callers, rest and keyword-rest frames,
signal payloads and entry classes separate from register contents.

```sh
make -j2 NATIVE_EXECUTORS=1 </dev/null
for t in sa-types sa-facts; do
  BENDER_TOOLS="$PWD/tools" BENDER_NO_PROFILE=1 ./build/bender "test/suite-$t.ben" </dev/null || exit 1
done
make NATIVE_EXECUTORS=1 test-install-aot </dev/null
```

260 type and 31 facts checks passed after selective integration. A
reflected `candidate` obtained from `curenv` can run with a string after
a tuple-only direct call or a keyword after boolean-only evidence. The
earlier singleton in both reports was unsound. Keep aliases of actual
reflectors conservative without penalizing a user function named `curenv`.
`record/define` returns `:core/record-type`, not `:function`.

`583e03b40` combines S1 and S2. Relative to the S1 tip, the CFA module
adds only S2's open-parameter query. Track every precision loss and
compare emitted files, including installed `BENDER_TOOLS` lookup. Extend shape snapshots
to general CFG joins: retain only fields with valid provenance on every
incoming edge; model missing/nil separately; invalidate on possible escape
or mutation. Keep bottom during direct-call convergence and widen unresolved
entries at the end. Validate branches, recursive calls, variable arity,
shared cells, resumed fibers and container-as-callee paths with VM witnesses.

**AI-authored push-time precision.** At `820cc570e`, the second argument
of `(candidate 1 nil 3)` also picked up the later `printf` format string
and C function from the same register. `7cd7c9927` checks up to three
adjacent literal loads in branch-free code, stopping on the nearest write
or any other opcode. Four assertions failed on the parent. S2 280/280
and P7 31/31 passed normally and in both verifier arenas; CFA 555/555
passed normally. Independent Sol review cleared this diagnostic.

Replaying all eleven I1 check profiles changed one of 70 P7 snapshots:
Fannkuch `go`'s final three parameter sets changed from TOP, function or
number, number to three numeric singletons. The first three remain TOP.
The VM observed one entry with two tuples and four numbers. This observation
does not justify narrowing the other static inputs.

## S3

**Polyvariant specialization.** After S1/S2 and [P7](profiles.md#p7),
first report candidate copies by definition, arity and argument classes.
Use I1 hot sites with one dominant signature and a real cold alternative.
Set a per-definition and whole-build limit, deduplicate recursive requests,
and stop at a generic boxed version. Record the reason for every clone or
refusal. Require [P4](profiles.md#p4) exits before emitting. Test alternate
types, stale training, changed captures and recursion over budget; compare
VM result bits, errors, deopt counts and instructions with cloning disabled.

**AI-authored diagnostic.** `efcb3e626` introduced the
offline census. Independent review found that `(:number)` and `[:number]`
could falsely supply two alternatives. `289084523` rejects bracket tuples
and non-VM signature tags. Sol cleared the correction. `67786de95`
combines it with `7cd7c9927` and the `5d9cb95a4` manifest runner.
The joint checkout passed census 58/58 in three modes, S2 280/280 and
P7 31/31 normally. Selective integration at `1d9329979` reproduced all
three counts normally and in both GC verifier arenas with the matching
`baa58271b` runtime. The eleven census reports matched `67786de95` after
normalizing the two checkout roots. `56e5d9411` adds installed-tool
coverage. The AI-run installation test passed both discovery modes,
including the installed P7 report and census. Callgraph passed 265/265,
the native entry-cost test passed and all 542 default golden cases
were byte-identical against `7d1598f21`. This comparison covers the
selective integration, not the held compiler changes at `820cc570e`.
Rerun from the checkout root with Python 3 and Make:

```sh
make -j2 NATIVE_EXECUTORS=1 </dev/null
make NATIVE_EXECUTORS=1 check-sa-copy-census ARGS='--out build/i1-census' </dev/null
```

The AI-run check used `S3_BENDER=/private/tmp/bender-compiler-guard-check/build/bender`
from the identical `820cc570e` runtime sources. All eleven VM oracles passed.
Among 70 eligible definitions, 67 had one observed vector and two had
no evidence. Only JSON `serialize` had alternatives: 308 numbers, 188
tuples, 44 structs and 44 strings. None reached 75% of 584 calls.
Zero copies qualified. Retain the two-copy, 256-word per-definition and
4,096-word build limits. Next inspect caller contexts and other inputs;
P7 does not identify caller PCs or prove live closures. See
[the panel instructions](../internals/sa-copy-panel.md).

## S4

**First AI-authored diagnostic.** `09bed9d7d` isolates the three files
from `1ec70187e` on `26ea16f0e`. The [tuple index report](../internals/sa-index-evidence.md)
uses only `disasm`. At PC 9, the two-arm loop's strict `in` has an
immutable extent of three and a signed index in [0, 2] after a widened
backedge and a fresh comparison. The report cannot authorize execution
or remove a check. Independent Sol review cleared the scoped proof.
`test/suite-sa-index-evidence.ben` passed 96/96 normally and in both
verifier arenas. The isolated tree's exact-integer suite passed 35/35
and both native integer scripts passed on the `baa58271b` runtime.
The 43/43 exact-integer result was on the larger compiler branch.

**AI-authored register shift diagnostic.** `b92f6e7de` and `8f4887f0d`
isolate the [u32 report](../internals/sa-u32-evidence.md) from
`786fb50b7` and `73a3a223a`. At PC 2, word 66072, 2³²−1 shifted
right logically by `-1` yields `1` after masking the count to 31.
Parameters require live guards. Independent Sol review found a suffix
jump that revisited a previously proven site with 2³² and
raised at that same PC. A second case returned `2` instead of the first
visit's `4`. The correction follows both successor paths and withholds
facts on reentry or an unknown transfer. Sol recheck passed 16 additional
probes. The shift and index suites passed 192/192 and 96/96 normally and
in both verifier arenas on the source-matching `baa58271b` runtime.
The isolated staging also passed the existing native exact-integer
(35/35), ranges and operations controls. These exercise existing native
code; the new report is diagnostic only.

**AI-authored induction diagnostic.** `fbedda1ce` identifies the contiguous
`len`, `lt`, `jmpno`, `in`, `addim`, `jmp` loop. At the two-arm PC 9
witness it reports reads [0, 2], updates [1, 3] and exit index 3. It
checks every entry, including the last increment, and rejects alternate
entries, extra writers, suffix reentry and marked words. Independent Sol
review cleared the scoped proof. Joint `8d9ae34f0` passed 157/157 index
and 192/192 shift checks normally and in both verifier arenas. Native
integer exact (35/35), ranges and operations passed using the matching
`baa58271b` build in `build/` (the exact suite calls `./build/bender`).

**Hoisted limit.** `8f17bd5ea` also accepts a latch to `lt` immediately
after `len`. Every entry must execute `len`, and `in` cannot overwrite
the hoisted limit. The VM counterexample for a clobbered limit exits at
1 rather than 3. Recomputing `len` each time still permits that alias.
Independent Sol review cleared the diagnostic. Joint `f4ef79a8e` passed
195/195 index and 192/192 shift assertions normally and in verifier
arenas 0 and 1. These results do not authorize removing a bounds check.

**Integer and range facts.** Seed exact constants and proven loop induction
variables in the existing bytecode walk. Model signedness, integrality,
width and possible overflow separately. Join ranges conservatively, widen
backedges and reject unsound narrowing across NaN, infinity, negative zero,
fractional values, overflow or conversion boundaries. Next generalize
the unit-step proof and its [bounds](goose.md#10) to more loop shapes. Use
`make NATIVE_EXECUTORS=1 test-native-int-ranges test-native-int-ops </dev/null`
and `test/suite-native-kernel-int-exact.ben`. Add endpoint, negative,
2³¹/2³², 2⁵³ and wraparound tests before removing a check.

## S5

**Interprocedural escape.** The AI-authored [S5 diagnostic](../internals/sa-escape-evidence.md)
at `7bb8c35c0` plus `05f6d9fc2` follows one fresh array through straight-line
calls to exact function constants. A forwarded alias can be consumed by a
length read; returning that alias from the root refuses. On `7bb8c35c0`
the valid word 4294901803 in `(length @[-1])` threw during breakpoint
inspection. The low-byte fix passed 74/74 plus the separate inventory's
65/65 normally and in verifier arenas 0 and 1. A stack-limit error can
still expose a pending argument via `debug/arg-stack`. No placement
authority follows from the normal-path verdict.

`73548c726` adds a per-frame inventory of original `mkarr` PCs and
`:last-modeled-use` in completed frames. The root allocation at PC 4
is forwarded at PC 7. `relay` reads its alias at `ret` PC 0, and
`read-length` consumes the returned alias at `len` PC 2. Pending
arguments survive source-slot overwrites. A refused frame withholds its
last use; its syntactic inventory still includes unreachable sites.
Sol review cleared this diagnostic. The AI-run evidence and separate
compile-inventory suites passed 127/127 and 65/65 normally and in both
verifier arenas. A final read does not establish that the object is dead.

`6880c6919` adds original `mktab` sites separately from the array
inventory. A scalar-only table built at PC 3 survives a copy and source
clobber. The alias is read at PC 7 and overwritten by a miss at PC 9.
Writes, passing the table to a call and unknown keys refuse. Sol review
cleared the normal-path diagnostic. Joint `8d9ae34f0` passed 268/268
and 65/65 normally and in both verifier arenas. No live authority.

**Forward joins.** `660f8f95f` models both successors after the fresh
allocation, and forward edges in exact callees. Only matching facts,
including formal origins and loaded function indices, survive. Pending
arguments must agree and divergent uses need a later common read. At
`choose-copy` both paths reach `len` at PC 7. Sol review found that a
wide predecessor could leave 1,000 dead slot facts' worth of storage
in each later clone. `6cbdab284` rebuilds the intersection in a fresh
table. Independent review cleared the correction. At `f4ef79a8e` the
AI-run `suite-sa-escape-joins.ben` passed 112/112 alongside the 268/268
escape and 65/65 inventory suites in all three configurations. Follow
the [rerun instructions](../internals/sa-escape-evidence.md#reproduce).
Multiple exits, loops and differing call targets still refuse.

Next extend [#11](goose.md#11) and use S1 call sets.
Summarize argument retention, result aliases, captured cells and heap
stores. Join every possible callee and iterate recursive components; an
opaque callback, spawn, native boundary or unresolved target must escape.
Compare summaries to a corpus with one explicit escape at a time, including
exceptions and suspended frames. Only then choose scalar, stack or region
placement with original-PC materialization. Require heap/old-holder
verification under forced GC, identity and mutation parity, and measured
reductions in births and peak RSS.

## S6

**Closure layout.** The [#12 census](goose.md#12) rejects the local
shortcut. Classify each capture as immutable value, shared writable cell
or unknown. Find nonescaping closures whose callers are proven by S1/S5;
start with one `reduce` callback. Model capture rebinding and transitive
upvalues before lifting or flattening. Test two closures sharing a cell,
two instances of one definition with different values, debugger access,
marshal and resume after GC. Run `test-native-captured-state` and
`test/suite-fiber-capture.ben`. Require an actual drop in closure storage
or calls and identical generic fallback behavior.

## S7

**Effects.** Begin with diagnostics for reads/writes by location, allocation,
exceptions, yield, polling, dynamic lookup, external effects and unknown
callbacks. Combine over S1 call sets and recursion. Treat an unmodeled
operation as potentially effectful. Identify one redundant expression or
loop invariant with no interfering alias, using S8. Add counters for
callback order, an error on an untaken path, a mutation and a yielding
callee. Do not hoist a trap, allocation, poll or observable FP operation.
Require trace, frame PC, result bits and ordering parity before CSE/LICM.

## S8

**Aliasing and mutation.** Assign allocation identities to fresh containers
and propagate through moves, arguments, returns, captures and shaped reads.
Join may-alias sets at branches; kill immutable assumptions after stores,
resizes, escape or reentry. Distinguish immutable backing from an immutable
binding to a mutable array. Probe two parameters referencing the same
object, nested aliases, branch-only writes and replaced backing storage.
Use `test/suite-native-array-{result,store}.ben` and the [shape lifetime
oracle](goose.md#9). Require a witnessed refusal or invalidation for each
mutant before selecting unboxed layouts.

## S9

**Constants and dead code.** Use S1/S2 joins, S7 effects and S8 mutation
facts. Propagate only values stable across all incoming edges. Preserve
dynamic bindings, reflective access, identity, exceptions, debugger PCs,
GC-visible allocations and polls. Begin with a report of removable
branches, then one pure scalar case. Check both CLI and AOT with a
shadowing/redefinition case, an effectful unused result and an unreachable
throw. Inspect emission and DCE manifests, require all VM observations and
explain every changed golden. No second IR.

## I2

**Close the idiomatic gap in the compiler.** I1 measured 88 successful
style/mode/size executions. In the [gap report](../internals/idiomatic-gap.md),
native ratios included nbody 110.04×, Fannkuch 72.13×, spectral norm 52.50×,
OpenSimplex 37.20×, SHA-256 35.39× and Nsieve 25.34×. Prioritize a hot
region with a demonstrated entry, not an isolated tiny callback.

* The [boot reduce oracle](../internals/idiomatic-reduce-preflight.md)
  passed 22 cases. An iterator-only entry displaces at most four opcodes
  per callback. `0fc3ea9a9` made a separate arithmetic leaf 10.10% worse
  in instructions and 1.36% worse in RSS. Keep both off.
* Trace `doseq`, `dotimes` and `reduce` over `range` to original bytecode.
  Guard actual bindings and callback identity; form a counted loop only
  if it includes enough callback work. Then try `map`/`filter`/`->>`
  fusion and eliminate redundant `if-let` and destructuring work.
* Compare nil/false accumulators, empty inputs, mutation, growth/shrink,
  throw cutoff, yield and hidden shadows against the VM. Check callback
  count/order, short circuit, allocation pressure and poll fairness.

```sh
BENDER_NO_PROFILE=1 ./build/bender --no-jit test/suite-idiomatic-reduce.ben </dev/null
make NATIVE_EXECUTORS=1 test-idiomatic-runner </dev/null
make NATIVE_EXECUTORS=1 check-idiomatic ARGS='--log-dir build/idiom-check' </dev/null
make NATIVE_EXECUTORS=1 bench-idiomatic ARGS='--log-dir build/idiom-bench' </dev/null
```

Compare all eleven pairs and both modes with [D2](followups.md#d2).
Require measured convergence to the imperative ports without source hints.

## I3

**Wait for I2.** Keep the old ports as controls until the idiomatic versions
meet the same oracles and performance. Convert one benchmark, example or
test at a time, preserving inputs, operations, output formatting, error
behavior and coverage. Rerun both idiomatic targets and `make
NATIVE_EXECUTORS=1 test </dev/null` each batch. Keep the paired manifest
reproducible; coordinate self-hosted changes with [E3](followups.md#e3).

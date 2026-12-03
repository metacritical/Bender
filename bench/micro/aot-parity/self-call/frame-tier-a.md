# Candidate A: keep this exact Fibonacci shape for further study

AI-authored experiment under user direction, based on `6ba541be1`. Candidate A
passed the [one-day triage bar](../frame-tier-design.md#first-experiment--prepared-commands-not-run):
isolated warm `fib(20)` took **183.25 µs vs 489.50 µs** for the VM. It won
**8/8** paired blocks; the median paired ratio was **0.374**, below the
predeclared 0.85 ceiling. This is one recognized recursive shape, **not suite
parity, a production tier, or authorization for the trampoline wave**.

| Arm | Warm median (µs) | Frame wins / 8 | Frame/control paired ratio | Executor entries / invocation |
|---|---:|---:|---:|---:|
| Same-build VM | 489.50 | 8 | 0.374 | 0 |
| Existing integrated AOT | 487.25 | 8 | 0.378 | 0 |
| Candidate A | **183.25** | — | — | **1,679** |
| Rejected self-link, unchanged control | 819.75 | 8 | 0.221 | 43,890 |

All arms used the same counter-free executable, emitted image and runtime
archive, on Apple arm64 with Clang `-O2` and FP contraction disabled. Stock
AOT emitted no `fib` executor (`lds` unsupported); the old self-link only
served as a control, not as part of A. Eight serial blocks balanced launch
order, with 12 warmups and 40 samples per arm per block. The timer covered
`bender_continue` through all quantum resumes, not fiber creation or image
startup. Entries are from the same caller in the audit build; an untimed
LLDB run of the actual timing binary stopped in the sampled caller and
then in the accepted executor body. The disassembly shows only a TLS
lookup at entry and direct calls to the cold GC seam, no generic call
or return helper in the body.

## What ran

The private static parity adapter admits only the ten exact words, six
slots, zero constants and captures, exact flags and fixed arity through
the existing verifier. Admission is independent of the function name.
Entries start at PC 0, validate `+0..20` by bits and require default FPCR.
The executor follows direct labels and stores every original slot in
real frames. It keeps the fused polls, both GC gates and the 64-transition
cap. Growth and pre-poll refusals return the unexecuted call to the VM;
due collections run with the already-committed frame state and then
leave to the VM. Only children pushed in the same entry are popped there;
entrance and other general returns, nonzero resume PCs, and observer
paths stay in the VM. No shipped source, layout, wire format or public
entrypoint changes; ordinary `--aot` cannot select this adapter.

## Proof

- All 21 boxes for `fib(0..20)` matched the VM and the independent vector
  SHA-256. The shared Julia witness counted **21,891** frames and returned
  **6765**. The Bender arms matched **10,945/10,945** pushes and pops,
  **11,003/10,996** poll attempts and **58/51** retries at PCs 5/7.
- A Fib-specific adaptation of the Mandelbrot differential exercised
  **1,265 cases**: inputs × budgets × FP modes, all nine nonzero resume
  PCs, and targeted seam/error cases. Including vector and ancillary
  checks, it matched **1,811 resumes**, **1,010 parks**, and **109,008,706
  ordered trace words**. It forced one actual collection at each of the
  call and return gates and saw **two actual stack growths** in `fib(20)`.
  Sixteen structural variants were refused.
- A real queued peer observed the interrupted worker at PC 7. The worker
  resumed through **109** total parks to **6765**. The separately paired
  `fib(20)` trace reached **18** parked frames. The candidate handled
  **20,212 pushes**, **18,302 pops** and **100 parks** directly, with
  **216 push-cap exits** and **99 pop-cap exits**.

No full suite or scored panel ran. The experiment did not isolate
individual edge costs, certify another build mode, or justify expanding
admission. See the [path-free receipt](frame-tier-a.json) for block
medians and native/VM counts. To reproduce from a static build:

```sh
make NATIVE_EXECUTORS=1 HAS_SHARED=0
python3 -IB bench/micro/aot-parity/self-call/frame-tier.py prepare build/frame-tier-a
python3 -IB bench/micro/aot-parity/self-call/frame-tier.py verify build/frame-tier-a
python3 -IB bench/micro/aot-parity/self-call/frame-tier.py measure build/frame-tier-a
```

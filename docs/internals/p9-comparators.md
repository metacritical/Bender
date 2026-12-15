# P9: SBCL correctness coverage and Stalin prerequisite

AI-authored verification and report. Evidence is from `baa58271b` on
macOS 26.6.2 (arm64) with Homebrew SBCL 2.6.11. This is a check-size
correctness result. It contains no timed samples and does not enroll
additional arms in either panel.

## Reproduce

```sh
python3 -B bench/micro/extended/p9-check-comparators.py
```

The tool needs Python 3 and local SBCL (`PATH` or `SBCL`). It checks
the [pinned extended source review](../../bench/panel_scope.py), uses the
manifest's SBCL executable build and check arguments, and validates stdout
with the existing extended oracle checker. It disables user and system SBCL
init files and removes the temporary executables after the run. It uses no
other panel toolchains. The normal extended smoke path excludes the two
threaded entries by default and does not exercise their reader variants.

## Stalin Scheme: unavailable on this host

No executable was found on `PATH` under `stalin` or `stalin-scheme`, in
the checked local install locations, or at the documented source checkout
`~/Development/Projects/stalin/stalin`. That checkout (`3512824660`, Stalin
0.11 sources) contains a Debian packaging wrapper pointing at
`/usr/lib/stalin/stalin`, which was also absent. There was no installed
candidate to execute. No installation, download, compiler build, or port
was attempted.

Rerun with `--stalin /path/to/stalin` to verify an existing candidate
outside the search locations. A working candidate must pass `-version`,
compile a tiny Scheme program with its existing toolchain, and run the
produced executable with exact stdout `42\n`. A found or explicitly named
candidate that cannot complete those steps is reported as **failed**;
automatic discovery finding no candidate is **unavailable**. This probe
does not qualify any Stalin benchmark port.

## Extended SBCL results

All nine eligible stock single-thread entries matched the manifest.
The two upstream threaded entries both built; one matched and one was
blocked before running. Both reviewed serial reader variants matched.

| Workload | Check input | Comparator | Stock `sbcl` |
|---|---|---|---|
| binarytrees | `10` | exact | Pass |
| merkletrees | `10` | exact | Pass |
| nbody | `1000` | numeric, abs. tolerance `2e-9` | Pass |
| spectral-norm | `100` | numeric, abs. tolerance `2e-9` | Built; blocked by invalid worker count |
| fannkuch-redux | `7` | exact | Pass with four upstream workers |
| nsieve | `4` | exact | Pass |
| lru | `100 10000` | exact | Pass |
| coro-prime-sieve | `100` | exact | Pass |
| json-serde | `sample 10` | MD5 of each of the two raw serialization lines | Pass |
| sha256 | `2` | exact | Pass |
| opensimplex | `1` | numeric, abs. tolerance `0.0001` | Pass |

* `spectral-norm/sbcl`: the installed SBCL has `:sb-thread`. The upstream
  `get-thread-count` returned `-1` from `sysconf(84)` on this host. The
  dispatcher divides the row count by this value to obtain its loop step;
  a nonpositive count or a count greater than `N` cannot give a positive
  step. The probe calls the stock `get-thread-count` and skips the stock
  workload when that precondition fails. This is a platform blocker for
  the threaded run, not an oracle failure.
* `fannkuch-redux/sbcl`: the stock entry uses four `sb-thread` workers,
  despite the manifest's one-thread environment settings. Passing the
  check does not make it eligible for the single-thread panel.
* `spectral-norm/sbcl-upstream-serial-branch` and
  `fannkuch-redux/sbcl-upstream-serial-branch`: the tool loads the same
  pinned sources with `:sb-thread` temporarily removed from Lisp reader
  features. This selects the existing `#-sb-thread` branches, and the
  feature is restored before dumping the executable. Neither source is
  edited. They are separate arms and do not fill the stock `sbcl` cells.

The [work policy](../../bench/micro/extended/panel-work-policy.json)
still classifies serial spectral norm as **inequivalent**: it divides the
vector term directly, while Bender forms the reciprocal and then
multiplies. Serial Fannkuch is a **separate variant**: it visits all `n!`
permutations but uses generated unrolled flips. The stock SBCL prime sieve
passes its output check using closures; its mechanism differs from
Bender's fiber transfers. The rest of the existing review classifications
remain in force. Oracle parity alone does not establish matched work,
bench-size parity, or speed.

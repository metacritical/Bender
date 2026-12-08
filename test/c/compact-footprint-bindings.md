# Darwin allocation-binding sentinels

These AI-authored, opt-in controls qualify forwarding and call visibility before a memory ledger is considered. They do **not** implement a ledger, measure bytes/RSS, prove all allocation paths, alter Bender GC, or provide a public record API. They are not in the production build or ordinary test selection.

Qualified configuration: arm64 macOS, Apple Clang, ordinary ANE-disabled Bender object and default arena/array settings. The separate dylib uses typed interpose tuples and direct public libSystem forwards. The caller links no dependency on that dylib: three weak test controls are selectively permitted unresolved, so missing insertion must fail. There is no `dlsym` or image-wide flat-namespace mode: two-level linkage is retained, with weak flat lookup limited to the three test controls. The test dylib contains replacement wrappers; production allocator source is unchanged.

A standalone build example from the repository root:

```sh
mkdir -p build/compact-record-footprint
xcrun --sdk macosx clang -std=c11 -O2 -g -Wall -Wextra -Wpedantic -Werror \
  -Wstrict-prototypes -Wconversion -fno-builtin -fvisibility=hidden -fno-common \
  -dynamiclib test/c/compact-footprint-interpose.c \
  -o build/compact-record-footprint/interpose.dylib
xcrun --sdk macosx clang -std=c11 -O2 -g -Wall -Wextra -Wpedantic -Werror \
  -Wstrict-prototypes -Wconversion -fno-builtin -fvisibility=hidden -fno-common \
  test/c/test-compact-footprint-bindings.c -pthread \
  -Wl,-U,_cfp_arm -Wl,-U,_cfp_snapshot -Wl,-U,_cfp_simulate_reentry \
  -o build/compact-record-footprint/bindings
python3 - <<'PY'
from pathlib import Path
import json, os, subprocess
p = Path('build/compact-record-footprint').resolve()
env = dict(os.environ, DYLD_INSERT_LIBRARIES=str(p / 'interpose.dylib'))
r = subprocess.run([str(p / 'bindings')], env=env, capture_output=True, timeout=15)
assert r.returncode == 0 and not r.stderr, (r.returncode, r.stderr)
d = json.loads(r.stdout)
assert d['armed'] == dict(malloc=1, calloc=1, realloc=3, free=5,
    posix_memalign=2, aligned_alloc=2, mmap=2, mprotect=2, madvise=2, munmap=2)
assert d['armed_nested'] == d['armed_foreign'] == 0
assert d['simulated_nested_refused'] == d['foreign_owner_refused'] == 2
assert len(d['semantic_errno_inactive_equals_armed']) == 22
print(r.stdout.decode(), end='')
PY
```

Use an owned subprocess watchdog when qualifying a new build. Require exit 0, complete expected JSON, and empty stderr; exit status alone is insufficient. Running without insertion must fail with status 3. The reviewed negative variant omitting only `mprotect` failed with status 4 and the expected coverage diagnostic. Neither negative is a successful workload result.

The standalone caller checks ten symbols, payloads, 22 inactive-versus-armed errno cases, simulated synchronous reentry and a synchronized real non-owner thread. The controls require quiescent owner-only arm/snapshot boundaries. They do not support concurrent snapshots, signals, abnormal unwind, or arbitrary helper internals.

`test-compact-footprint-runtime-bindings.c` is a separate no-graph smoke linked against the **ordinary**, matching Bender object/header/config and unchanged compact arena fixture, never the dylib. Each `bender` or `cra` mode runs in a fresh process. Qualifying a new artifact requires independent source/import review, a bounded run, explicit pre/post hashes, structurally validated phase rows and empty stderr—not just using the standalone example command.

The recorded ordinary-image smoke exercised seven distinct symbols with zero observed nested/foreign calls. `madvise` and fallback `posix_memalign` were imported but unexercised; `aligned_alloc` was absent from that ordinary image. CRA observed its expected `calloc`/`free` counts. These are aggregate return-path counts, including `free(NULL)` if present, not callsite attribution, successful OS-advice accounting or complete allocator visibility. The retained main-thread signal alternate stack is intentional.

A future pointer/byte ledger, caller-origin audit, OS-range model, and matched whole-footprint comparison each need separate implementation and verification. No memory reduction or performance conclusion follows from these sentinels.

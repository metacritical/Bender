# WPO plan addendum: parallel AOT compilation

AI-authored strategy under user direction. This extends the [original plan](wpo-plan.md).
Track delivery in the [implementation checklist](wpo-progress.md). The
stage table describes the broader plan. The [Phase 9 implementation](#phase-9-independent-native-c-translation-units)
below describes what the compiler can generate today.

## What can run concurrently?

The planner should minimize elapsed time from source to executable. Use one
dependency graph and one worker budget across Bender analysis, profile-guided
optimization (PGO), native code generation and the C compiler.

| Stage | Parallel work unit | Ordering and correctness requirements |
|---|---|---|
| Module loading | Read and parse independent modules | Preserve reader settings, import order, macro expansion, generated names and observable initialization. Never replay macros in workers. |
| SSA construction | One resolved function | Freeze lexical identities and capture information first. Preserve source locations and recovery PCs. |
| Local type inference | One function | Read immutable inputs and publish summaries keyed by stable function IDs. |
| Whole-program analysis | Independent strongly connected components of the dependency graph | Group mutually recursive functions. Schedule ready components in the direction required by each analysis. Revisit affected consumers when facts change. |
| Escape, alias and effect analysis | Independent worklist entries | Merge changes deterministically at round boundaries. Preserve conservative results at convergence limits and retain serial iteration where order matters. |
| PGO evidence | Independent profile files or validation partitions | Validate source, dependencies, compiler, options and bytecode identities. Select compatible epochs in defined order. Keep workload replay ordered and isolated. |
| Specialization | Candidate proofs and cost estimates | Apply global budgets and deterministic tie-breaking after collecting candidates. Counts guide ranking; proofs or guards authorize execution. |
| Native executor generation | One function or kernel, batching small units | Use private output buffers. Merge in stable ID order with shared declarations, descriptors and registrations emitted exactly once. |
| C compilation | Independent launcher and balanced native translation units | Partition only at verified linkage boundaries. Preserve shared state, symbol identity, strict numeric flags and cross-unit references. Keep indivisible units intact. |
| Linking and publication | One final ordered link | Wait for every required object. Preserve argument order, run applicable parity checks and atomically publish only a successful candidate. |

## Phase 9: independent native C translation units

Whole-program analysis still sees the complete program. After selecting
native executors, the emitter can place their bodies in separate `.c` files.
Each file is a **translation unit**: the C compiler can compile it on its
own, and the build can reuse its object file independently. The files share
declarations through a header. Including all the `.c` files in `native.c`
would leave the C compiler with only one native compilation task.

### Example: four native units plus the launcher

From a native checkout with `make all`, Python 3 and a host C toolchain,
use a fresh fixture directory:

```sh
python3 -B bench/wpo_scale.py --out build/parts-demo --definitions 512 --density 8
BENDER_NATIVE_EXECUTORS=1 BENDER_AOT_PARTITIONS=4 BENDER_AOT_JOBS=4 \
  BENDER_AOT_TASK_TRACE=1 ./build/bender --aot build/parts-demo/main.ben \
  --native --no-auto-pgo -o build/demo
```

For this fixture the build graph is shown below. Solid arrows show build
dependencies. Dashed arrows show where validated cache entries can supply
outputs. Each object can be compiled or restored independently.

```mermaid
flowchart TB
    S["Bender sources and imports"] --> W["Whole-program analysis and executor selection"]
    W --> E["Native C emitter"]
    W --> M["Image generator"]
    E --> H["native-parts.h<br/>Shared declarations"]
    E --> F["native-parts.jdn<br/>Ordered secondary filenames"]
    E --> P["native.c<br/>Descriptors and registration"]
    E --> A["native-part-1.c"]
    E --> B["native-part-2.c"]
    E --> C["native-part-3.c"]
    M --> L["demo.c<br/>Launcher and image"]
    F --> Q["AOT planner<br/>Validate inputs and schedule ready tasks"]
    H --> Q
    P --> Q
    A --> Q
    B --> Q
    C --> Q
    L --> Q
    subgraph T["Five independent object tasks · up to four concurrent jobs"]
        O0["launcher.o"]
        O1["native.o"]
        O2["native-2.o"]
        O3["native-3.o"]
        O4["native-4.o"]
    end
    Q --> O0 & O1 & O2 & O3 & O4
    K["Validated object cache"] -.-> T
    O0 & O1 & O2 & O3 & O4 --> J["Ordered link or validated link reuse"]
    R["Runtime archive and libraries"] --> J
    V["Validated executable cache"] -.-> J
    J --> G["Parity gate when required"]
    G --> X["Publish build/demo"]
```

The exact source-to-object mapping is also available in plain text:

```text
             Whole-program analysis and executor selection
                                  |
                    Native emission and image generation
                                  |
      Generated inputs under build/                 Staged objects
      demo.c                              -------> launcher.o
      demo-native/
        native-parts.h   shared by native units
        native.c                          -------> native.o
        native-part-1.c                   -------> native-2.o
        native-part-2.c                   -------> native-3.o
        native-part-3.c                   -------> native-4.o
        native-parts.jdn ordered list of secondary C files
                                                       |
                              ordered link with runtime and libraries
                                                       |
                                                   build/demo
```

The primary unit counts toward `BENDER_AOT_PARTITIONS`; the launcher is
additional. Four native units therefore produce five object tasks. With
four job slots, at most four tasks run at once. The scheduler waits for a
batch to finish before launching the next one. Object names are private to
the staging directory, which the driver removes after publication.

| Setting | Effect |
|---|---|
| `BENDER_AOT_PARTITIONS=2..64` | Upper bound on native units. Unset, `0` or `1` keeps a single `native.c`. Fewer eligible bodies can yield fewer files. |
| `BENDER_AOT_JOBS=1..64` | Maximum concurrent compiler tasks on supported builds. Default `1`. Changing jobs alone does not split `native.c`. |
| `BENDER_WPO_INCREMENTAL=1` | Opt into validated summary, object and link reuse. Repeat the same build at the same output path to test warm reuse. |
| `BENDER_AOT_TASK_TRACE=1` | Log each actual scheduler launch as `aot-task-start ID`. Cache hits skip those launches; validation can still run compiler probes and preprocessing. |

### Ownership and partition boundaries

1. **Select whole bodies.** [The loop emitter](../../tools/loop-executor.ben)
   separates an eligible executor's body from its descriptor while generating
   C. It keeps private helpers with the body. Main regions, inline sites,
   strips with resolved calls and candidates for primary-only array rewrites
   stay in `native.c`. No pass cuts a finished C file at guessed boundaries.
2. **Balance by emitted bytes.** [The partition writer](../../tools/native-partition.ben)
   assigns larger bodies first to the least-loaded secondary unit. Definition
   ID breaks size ties; lower unit number breaks load ties. Within a unit,
   bodies retain their original emission order. This is deterministic for
   identical inputs. A size-changing edit can move other bodies between units.
3. **Keep one owner for shared state.** `native.c` owns descriptors,
   bytecode words, constants, masks and registration order. Each moved
   executor defines its entry point and thread-local counters once.
   `native-parts.h` declares those symbols for the primary unit's dispatch
   and telemetry. Where needed, a primary-unit wrapper exposes the pure
   C-function helper to the other units.
4. **Publish the input list last.** The emitter invalidates any previous
   manifest before generation. It writes `native-parts.jdn` only after
   writing the header and C files. [The AOT driver](../../tools/aot-compile-driver.ben)
   reads the ordered basenames, rejects duplicates, unsafe paths and missing
   files, and never discovers inputs by globbing the output directory.
5. **Compile and link.** [The object planner](../../tools/aot-compile-objects.ben)
   preserves the stock floating-point flags and link order. The link depends
   on every object. The driver stages the result; trained binaries must still
   pass the existing parity gate before installation.

### Incremental builds and limits

[The object cache](../../tools/aot-compile-cache.ben) validates generated
inputs, preprocessing results, transitive headers, compiler identity and
settings. A changed shared header can invalidate several units. Link reuse
also checks object contents, runtime archive, linker inputs and search
dependencies. A hit on every object does not by itself authorize link reuse.
Object and link reuse currently require a supported Apple Clang/Xcode
toolchain. Unsupported toolchains still compile. Use a trusted private cache.

With no eligible bodies the emitter retains the monolithic native file.
Explicit partitioning rejects `BENDER_NATIVE_PC0_ENTRY=1`,
`BENDER_NATIVE_TVEC_REGION=1`, `BENDER_WPO_DIRECT=1` and
`BENDER_WPO_UNBOXED=1`. Unset `BENDER_AOT_PARTITIONS` for `-S` or `-E`.
Unsupported planner command lines use the stock compiler driver.

### Verification

Run `make test-wpo-native-partition` for executor placement, native execution,
forced fallback and stale-file checks. On macOS with Apple Clang, Xcode's
linker, Python 3 and `/usr/bin/openssl`, run `make test-wpo-incremental-parts`.
The AI-run 512-definition fixture reused all five objects and the executable
on an unchanged build. Editing one numeric kernel rebuilt the launcher,
primary unit and one secondary unit; two secondary objects were reused.
These are observed work counts for this fixture. Use `make test-wpo-rebuild`
to measure elapsed time separately.

## Scheduling and failure handling

1. Assign stable task IDs, input dependencies, outputs, estimated cost and peak
   memory. Reject missing dependencies and unresolved cycles before launch.
   Represent recursive analysis as a bounded fixed-point task.
2. Schedule ready tasks with the longest estimated remaining dependency path
   first. Break ties by stable ID. Estimate work from bytecode size, graph
   edges, generated C bytes and compatible historical timings. Rebalance
   queued work as workers finish. Keep small jobs serial when scheduling
   and data transfer would cost more than the work.
3. Bound active jobs by the requested limit, available CPU capacity and
   memory headroom. Account for compiler subprocesses and avoid nested worker
   pools. Retain an explicit one-job path and a serial fallback for unsupported
   inputs. Keep automatic parallelism opt-in until measured.
4. Isolate mutable compiler state, GC heaps and temporary outputs. Exchange
   immutable summaries or serialized data across process boundaries. Workers
   must never share live VM pointers or independently mutate global analysis
   tables. Collect diagnostics in deterministic order.
5. On failure, prevent dependent work from starting, reap children, clean up
   staging files and preserve the previous executable. Report the failing
   task and command. Never silently retry a failed compiler command as a
   successful serial build.

## Delivery and acceptance checks

- **Phase 8.5:** measure serial stages first. Compare 1, 2, 4 and higher
  bounded job counts where hardware and memory allow. Test actual overlap,
  dependency ordering, worker limits, failure cleanup and serial fallback.
  Use the [native jobs comparison](wpo-native-jobs.md), scaling fixtures and
  Trinexraft. Record wall time, CPU time, simultaneous process-tree peak
  memory, task counts, worker utilization and remaining serial work. Separate
  PGO-disabled, cold, compatible and stale-profile runs; report validation,
  merging and replay costs separately. Avoid concurrent unrelated builds.
- **Phase 9:** prune validated cache hits before scheduling. In fresh
  processes compare unchanged, leaf-edit and shared-dependency rebuilds.
  Require equivalent invalidation decisions and results at every job count.
  Scheduling order and worker count must never change optimization decisions.
- **Phases 11–16:** apply these boundaries to [progressive typed SSA](wpo-progressive-typed-ssa.md)
  as each pass becomes available. Keep new parallel passes independently
  switchable and compare them with their serial implementations.

Require byte-identical generated artifacts for behavior-preserving scheduling
changes. When partitioning changes file boundaries, compare the canonical
pre-partition C, symbol ownership, registration order and execution against
the serial build. Exercise VM parity, native fast paths, forced fallback,
GC, fibers, mutation order and recovery PCs. Run full correctness gates before
advancing. Keep the full cross-language benchmark at final integration.

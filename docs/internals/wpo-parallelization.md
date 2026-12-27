# WPO plan addendum: parallel AOT compilation

AI-authored strategy under user direction. This extends the [original plan](wpo-plan.md).
Track delivery in the [implementation checklist](wpo-progress.md). The planner
is under development; the table below describes intended capabilities.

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

# Stage0 external poll-count results

This AI-authored measurement uses the frozen Stage0 baseline `fixture-0` directly, without source changes, rebuilding, or relinking. It is evidence for this fixture and platform, not a proof for other binaries or a certification of every aspect of Stage0. Independent review remains outstanding.

## Result

| Entry PC | Poll fires | LLDB poll hits before invoke | Hits after invoke | Delta |
|---|---:|---:|---:|---:|
| 0 | no | 1 | 2 | **1** |
| 0 | yes | 2 | 3 | **1** |
| 1 | no | 3 | 4 | **1** |
| 1 | yes | 4 | 5 | **1** |

The first hit is a separate earlier accepted probe, not a fifth baseline case. The four case invocations are bracketed individually in the same unmodified process, rather than launched separately; the executable's harness invokes them sequentially. Each bracket contains exactly one breakpoint stop at `bender_native_poll`, and every hit has a recorded stack through `execute` and `invoke`. The poll-entry breakpoint recorded five total hits; the two boundary breakpoints each recorded four. Process and debugger both exited successfully.

## Reproducible evidence

Evidence directory: `/private/tmp/stage0-poll-count-20261124T011207Z-54709`. The definitive commands and transcript are `bracket2.lldb` and `bracket2-transcript.txt`; `verification.txt` records the comparisons, statuses and hashes. `outside.stdout`, `outside.stderr`, `bracket2.stdout`, and `bracket2.stderr` are retained. The earlier `bracket.lldb` attempt used unresolved raw address breakpoints; it is retained for transparency and is not used for case counts.

The executable is `/private/tmp/stage0-cert.zYqd16qz/evidence/run1/fixture-0`. Its SHA-256 before and after the measurements was `f8361310c2a21bbf5e3b7c4637e2a56600341e23853fe68a06d74078c224d5dc`, matching the frozen baseline manifest. The frozen source is `inputs/fixture.c` and the corresponding disassembly is `evidence/run1/disassembly-0.txt` under that baseline directory.

LLDB set a symbol breakpoint on `bender_native_poll` with commands to print the backtrace and continue. The case boundaries were `main + 0x46c`, immediately before the `bl _invoke`, and `main + 0x470`, immediately after it. At each boundary LLDB recorded the poll breakpoint's cumulative hit count and registers `x23` and `x26`. The baseline disassembly shows `x23` selecting the bytecode entry at `main + 0x424` (address `0x100000afc`), and `x26` being stored to `auto_suspend` at `0x100000b18`; the four register pairs correspond in sequence to the four output cases. Stacks distinguish the earlier `main + 816` probe from the four `main + 1136` invocations. All offsets and register interpretations are specific to this image.

## Noninterference and limits

An ordinary run and the bracketed LLDB run both exited 0, and their stdout and stderr compared byte-for-byte equal; ordinary stdout also matched the frozen baseline `result-0.txt`. The debugger commands read registers and stacks and continue; they do not intentionally change target data, registers, or control flow. Software breakpoints necessarily transiently modify instruction memory and alter timing, so matching output, exit status, and unchanged on-disk hash demonstrate the observable checks performed, not a general proof of absence of all debugger effects on program state or timing. No source/runtime edits were made as part of this measurement.

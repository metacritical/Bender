# Phase3 Track N1 — main-region native boundary design

AI-authored read-only design under user direction. No builds/tests/workload runs, implementation, commits/pushes or timings.

1. Read current division/C-call/error/GC/frame contracts and buffer push-byte implementation.
2. Design exact numeric divide and allowlisted direct-C-call transitions, including original poll/PC/roots/argument/result/error behavior.
3. Record remaining boundaries, realistic dynamic transitions, no-go list and required differential matrix in aot-main-region-v2-design.md; send parent for independent review before code.
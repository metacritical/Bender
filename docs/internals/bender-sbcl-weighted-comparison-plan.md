# Matched Bender and SBCL instruction comparison

**AI-authored measurement, user-directed.** Compare the exact weighted recurrence `total += i * scale` with Bender's committed resident loop and SBCL native compilation. Do not reuse the earlier unsupported24-instruction claim or rerun frozen S5 experiments.

1. Inspect committed Bender measurement artifacts and installed SBCL/compiler versions. Preserve original data and unrelated plans.
2. Fix equivalent source/arguments, numeric semantics, iteration/call counts and floating-point optimization policy. Independently review semantic comparability and prevent constant folding/closed-form replacement.
3. Compile SBCL and inspect actual generated loop disassembly; identify multiply/add/counter, checks, spills, allocation and interrupt/safepoint differences. Inspect the matched Bender executable; count only explicitly defined machine-code paths.
4. Execute a fixed, bounded measurement protocol with exact output checks, instruction counters and raw records. Report process-startup/boundary differences; do not interpret whole-process normalization as pure body instruction counts. No adaptive tuning or selected retries.
5. Save source, commands, versions, raw outputs, hashes and qualified comparison in docs. No push or unrelated runtime changes; no SBCL superiority/parity claim without matched evidence.
## Status (archived 2026-11-19)

IMPLEMENTED: GC-in-callee and resume-epoch tests corrected before timing; included in 4fde4268/0de7ea55.

# Known-call test evidence correction

AI-authored correction after Luna review. Keep frozen cohort unchanged unless tests expose production defect; no timings/commits/pushes.

1. Replace the incorrect forced-GC claim with a test that collects while the real callee frame is active and proves cycle counter advancement plus frame/root/result survival.
2. Add explicit callee-poll suspension/resume epoch advancement and next known-gate revalidation-branch evidence.
3. Correct bytecode-word mutation wording and audit hook definitions as test-only.
4. Run corrected test matrix, compare frozen binary hashes, document corrected evidence and notify parent/Luna when all builds stop.
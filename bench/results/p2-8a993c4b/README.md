# STALE: partial P2 run before df7e82a2

Partial benchmark run against tmp/p2-bin = 8a993c4b (P2 step 6), i.e. BEFORE
df7e82a2 (C inbox runs maybe_collect's global checks) and before f944b761
(GC shallow-mark order fix). Kept only for the record; do not quote it.

- Anything GC- or RSS-sensitive here is wrong for HEAD: rss-flat P2 peaked at
  220/418/820 MB (100K/200K/400K) from the df7e82a2 regression.
- Every `fenced-*-base` trial is exit -11: run.py ran wave-fenced with
  BENDER_SPAWN_BATCH=16, which hits the pre-P2 GC mark-order use-after-free
  fixed in f944b761 (see bench/results/p2-f944b761/README.md).

The full, current run is [p2-f944b761](../p2-f944b761/README.md).

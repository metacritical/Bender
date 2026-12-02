"""AI-authored opt-in matrix-fill transform for the Bender microbenchmark."""

_RNG_LOOP = """(defn buffer-rand! [buf n rng]
  (for _ 0 n (buffer/push-float64 buf :native (math/rng-uniform rng)))
  buf)"""
_BULK_RNG_LOOP = """(defn buffer-rand! [buf n rng]
  (var left n)
  (while (> left 0)
    (def chunk (min left 4096))
    (buffer/push-rng-float64 buf rng chunk)
    (-= left chunk))
  buf)"""
_MATRIX_PREFIX = """(defn randmatmul [n]
  (def rng (math/rng 1776))
  (def count (* n n))
  (def a (buffer-rand! (buffer/new (* count 8)) count rng))
  (def b (buffer-rand! (buffer/new (* count 8)) count rng))
  (def c (buffer/new (* count 8)))
"""
_ZERO_LOOP = "  (for _ 0 count (buffer/push-float64 c :native 0.0))\n"
_BULK_ZERO_LOOP = """  (var left count)
  (while (> left 0)
    (def chunk (min left 4096))
    (buffer/push-zero-float64 c chunk)
    (-= left chunk))
"""


def transform(source: str) -> str:
    """Replace only the RNG and zero fill loops in canonical or row-offset perf.ben."""
    rng_site = "\n" + _RNG_LOOP + "\n"
    zero_site = "\n" + _MATRIX_PREFIX + _ZERO_LOOP
    if source.count(rng_site) != 1 or source.count(zero_site) != 1:
        raise ValueError("expected one canonical buffer-rand! and randmatmul fill site")
    return source.replace(rng_site, "\n" + _BULK_RNG_LOOP + "\n").replace(
        zero_site, "\n" + _MATRIX_PREFIX + _BULK_ZERO_LOOP
    )

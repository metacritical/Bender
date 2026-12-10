"""AI-authored source-only LRU variants; never rewrite stock workloads."""
from qualification_runtime import replace_once


def live_count_variant(core):
    for old, new in (
        (":head nil :tail nil :len 0}", ":head nil :tail nil}"),
        ("(= (lru :len) (lru :size))", "(= (length m) (lru :size))"),
        ("(put m (old 0) nil)\n        (put lru :len (- (lru :len) 1)))", "(put m (old 0) nil))"),
        ("(put lru :len (+ (lru :len) 1)))))", "lru)))"),
    ):
        core = replace_once(core, old, new)
    return core


LCG_STOCK = '''(defn lcg-next [seed]
  (def lo (band seed 0xFFFF))
  (def hi (brshift seed 16))
  (def t (+ (* (% (* LCG-A hi) 32768) 65536) (* LCG-A lo) LCG-C))
  (% t 2147483648))'''
LCG_LIMBS = '''# AI-authored exact 16-bit limb reduction on the LRU's 31-bit seed domain.
(defn lcg-next [seed]
  (def lo (band seed 65535))
  (def hi (brshift seed 16))
  (def low (+ (* 20077 lo) LCG-C))
  (def high (+ (* 20077 hi) (* 16838 lo) (brshift low 16)))
  (bor (band low 65535) (blshift (band high 32767) 16)))'''


def limb_variant(source):
    return replace_once(source, LCG_STOCK, LCG_LIMBS)


# Round 34 mask/floor control; exact only on the finite UInt31 seed domain.
LCG_MASK_FLOOR = '''# AI-authored exact reduction on the LRU's nonnegative 31-bit seed domain.
(defn lcg-next [seed]
  (def lo (band seed 0xFFFF))
  (def hi (brshift seed 16))
  (def h (band (* 20077 hi) 32767))
  (def t (+ (* h 65536) (* LCG-A lo) LCG-C))
  (- t (* (math/floor (/ t 2147483648)) 2147483648)))'''


def mask_floor_variant(source):
    return replace_once(source, LCG_STOCK, LCG_MASK_FLOOR)

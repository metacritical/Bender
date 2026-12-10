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


def reuse_node_variant(source):
    # AI-authored benchmark-local control: private nodes, positive capacity.
    # Delete the old mapping before rekeying; keep full-cache occupancy fixed.
    return replace_once(source, '''    (do
      (when (= (lru :len) (lru :size))
        (def old (lru :head))
        (unlink lru old)
        (put m (old 0) nil)
        (put lru :len (- (lru :len) 1)))
      (def fresh @[key value nil nil])
      (put m key fresh)
      (push-back lru fresh)
      (put lru :len (+ (lru :len) 1)))))''', '''    (if (= (lru :len) (lru :size))
      (do
        (def old (lru :head))
        (unlink lru old)
        (put m (old 0) nil)
        (put old 0 key)
        (put old 1 value)
        (put m key old)
        (push-back lru old)
        lru)
      (do
        (def fresh @[key value nil nil])
        (put m key fresh)
        (push-back lru fresh)
        (put lru :len (+ (lru :len) 1))))))''')


def stable_length_variant(source):
    # AI-authored paired control: keep full-miss length handling, allocate
    # a fresh node instead of rekeying the detached node.
    return replace_once(reuse_node_variant(source), '''        (put old 0 key)
        (put old 1 value)
        (put m key old)
        (push-back lru old)''', '''        (def fresh @[key value nil nil])
        (put m key fresh)
        (push-back lru fresh)''')


def reuse_node_with_writes_variant(source):
    # AI-authored paired control: reuse the node but retain stock length writes.
    return replace_once(reuse_node_variant(source), '''        (put m (old 0) nil)
        (put old 0 key)
        (put old 1 value)
        (put m key old)
        (push-back lru old)
        lru)''', '''        (put m (old 0) nil)
        (put lru :len (- (lru :len) 1))
        (put old 0 key)
        (put old 1 value)
        (put m key old)
        (push-back lru old)
        (put lru :len (+ (lru :len) 1)))''')

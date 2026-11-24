#!/usr/bin/env python3
"""AI-authored offline word/mask model, NOT runtime admission or verifier."""
import hashlib, pathlib, random
P = pathlib.Path(__file__).resolve().parent
raw = (P / 'words.hex').read_text().splitlines()
words = tuple(bytes.fromhex(x) for x in raw)
assert len(words) == 100 and all(len(x) == 4 for x in words)
assert hashlib.sha256(b''.join(words)).hexdigest() == '52298a58b2fac3080d902bdeeebe0cd7abb4a0805dcfc1088fa9c2aa02cc8e9e'
mask = (sum(1 << pc for pc in list(range(44,49))+list(range(52,56))), 0)
expected = {44,45,46,47,48,52,53,54,55}
def match(ws, masks):
    return ws == words and masks == mask
# Independent PC-by-PC enumeration rather than recomputing the mask sum.
def verify(masks):
    return len(masks)==2 and all(bool(masks[i//64] & (1 << (i%64))) == (i in expected) for i in range(128))
assert match(words, mask) and verify(mask)
assert words[33] == bytes.fromhex('01030000')
for pc, target in [(45,56),(48,54),(53,47),(55,44)]:
    w=words[pc]; delta=int.from_bytes(w[2:4] if pc in (45,48) else w[1:4], 'little', signed=True)
    assert pc+delta == target
# Each bit of every exact bytecode word, each mask bit, plus mixed random changes.
for i in range(100):
    for bit in range(32):
        m=list(words); w=bytearray(m[i]); w[bit//8] ^= 1 << (bit%8); m[i]=bytes(w)
        assert not match(tuple(m),mask)
for bit in range(128):
    m=list(mask); m[bit//64] ^= 1 << (bit%64); m=tuple(m)
    assert not match(words,m) and not verify(m)
rng=random.Random(0x5031)
for _ in range(10000):
    m=list(words); i=rng.randrange(100); w=bytearray(m[i]); w[rng.randrange(4)] ^= rng.randrange(1,256); m[i]=bytes(w)
    assert not match(tuple(m),mask)
print('PASS: 3200 single word bits, 128 mask bits, 10000 seeded word mutants; branch targets; error PC 33')
print('mask:',*(f'{x:016x}' for x in mask))

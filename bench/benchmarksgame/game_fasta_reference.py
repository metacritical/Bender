#!/usr/bin/env python3
"""AI-authored independent FASTA oracle for the local Game benchmark (no timing)."""
import argparse
from bisect import bisect_right
from fractions import Fraction
from functools import lru_cache
from hashlib import sha256
from itertools import accumulate
from pathlib import Path

HERE = Path(__file__).resolve().parent
MOD, MULT, INC = 139968, 3877, 29573
SEED = 42
# TWO ends exactly one generator period after the initial seed at N=46656.
CHECK_SIZES = (0, 1, 11, 12, 20, 30, 143, 144, 1000, 6400, 6500, 46655, 46656, 46657, 400000, 700000)
ALU = (b'GGCCGGGCGCGGTGGCTCACGCCTGTAATCCCAGCACTTTGGGAGGCCGAGGCGGGCGGATCACCTGAG'
       b'GTCAGGAGTTCGAGACCAGCCTGGCCAACATGGTGAAACCCCGTCTCTACTAAAAATACAAAAATTAGCC'
       b'GGGCGTGGTGGCGCGCGCCTGTAATCCCAGCTACTCGGGAGGCTGAGGCAGGAGAATCGCTTGAACCCG'
       b'GGAGGCGGAGGTTGCAGTGAGCCGAGATCGCGCCACTGCACTCCAGCCTGGGCGACAGAGCGAGACTCCG'
       b'TCTCAAAAA')
HEADERS = (b'>ONE Homo sapiens alu\n', b'>TWO IUB ambiguity codes\n',
           b'>THREE Homo sapiens frequency\n')
ALPHABETS = (
    (b'acgtBDHKMNRSVWY', ('0.27','0.12','0.12','0.27')+('0.02',)*11),
    (b'acgt', ('0.3029549426680','0.1979883004921','0.1975473066391','0.3015094502008')),
)


def seed_after(draws):
    """Jump ahead by composing affine maps modulo MOD."""
    a, b, seed = MULT, INC, SEED
    if type(draws) is not int or draws < 0:
        raise ValueError('draw count must be a nonnegative integer')
    while draws:
        if draws & 1:
            seed = (a*seed+b) % MOD
        a, b = a*a % MOD, (a*b+b) % MOD
        draws >>= 1
    return seed


@lru_cache(maxsize=1)
def cycles():
    # Check the complete period, then convert each reachable state to a symbol.
    states, seen, seed = [], bytearray(MOD), SEED
    for i in range(1, MOD+1):
        seed = (MULT*seed+INC) % MOD
        if seen[seed] or ((i <= 32 or i % 512 == 0) and seed != seed_after(i)):
            raise ValueError(f'FASTA LCG period or jump mismatch at draw {i}')
        seen[seed] = 1
        states.append(seed)
    if seed != SEED or seed_after(MOD) != SEED:
        raise ValueError('FASTA LCG did not close its full period')
    out = []
    for alphabet, decimals in ALPHABETS:
        # Strict r < limit means the next column starts at ceil(MOD*limit).
        boundaries = [-( -v.numerator // v.denominator)
                      for v in (q*MOD for q in accumulate(map(Fraction, decimals)))]
        binary64 = tuple(accumulate(map(float,decimals)))
        last = len(alphabet)-1
        table = bytes(alphabet[min(last,bisect_right(boundaries,s))] for s in range(MOD))
        binary_table = bytes(alphabet[min(last,bisect_right(binary64,s/MOD))] for s in range(MOD))
        if table != binary_table:
            raise ValueError('FASTA rational cutoffs differ from binary64 lookup')
        out.append(bytes(table[s] for s in states))
    return tuple(out)


def repeat(period, offset, count):
    offset %= len(period)
    return (period * ((offset+count+len(period)-1)//len(period)))[offset:offset+count]


def render(n):
    if type(n) is not int or not 0 <= n <= 700000:
        raise ValueError('reference size must be an integer from 0 through 700000')
    iub, homo = cycles()
    body = (repeat(ALU,0,2*n), repeat(iub,0,3*n), repeat(homo,3*n,5*n))
    lines = []
    for header, seq in zip(HEADERS,body):
        lines.append(header)
        lines.extend(seq[i:i+60]+b'\n' for i in range(0,len(seq),60))
    return b''.join(lines)


def checked_digest(n, data, root=HERE):
    name = {400000:'input.400000.fa', 700000:'fasta.700000'}[n]
    expected = (root/'expected/perf'/f'{name}.sha256').read_text(encoding='ascii').strip()
    actual = sha256(data).hexdigest()
    if actual != expected:
        raise ValueError(f'FASTA {n}: generated digest {actual} does not match the reference pin')
    return actual


def write_verified_stdin(path):
    data = render(400000)
    digest = checked_digest(400000, data)
    # Exclusive creation: no replacing an existing input, including symlinks.
    with path.open('xb') as f:
        f.write(data)
    return digest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path, help='new file for the pinned N=400000 FASTA input')
    args = parser.parse_args()
    try:
        digest = write_verified_stdin(args.output)
    except (OSError, ValueError) as exc:
        parser.exit(1, f'FASTA input generation failed: {exc}\n')
    print(f'{digest}  {args.output}')


if __name__ == '__main__':
    main()

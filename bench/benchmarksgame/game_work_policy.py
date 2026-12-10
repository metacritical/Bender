#!/usr/bin/env python3
"""AI-authored advisory logical-work policy for reviewed local Game sources."""
import json
import re
from collections import Counter
from pathlib import Path

from game_receipt_audit import ARMS, CASES, H

HERE = Path(__file__).resolve().parent
PINS = HERE/'game-reviewed-sources.sha256'
PERF = {
    'fasta':700000, 'binary-trees':16, 'mandelbrot':1600, 'revcomp':None,
    'k-nucleotide':None, 'regex-redux':None, 'nbody':5000000,
    'spectralnorm':5500, 'fannkuch':10,
}
SOURCES = dict(zip(ARMS, ('{case}.ben', 'ports/julia/{case}.jl', 'sbcl/{case}.lisp',
                        'sbcl-best/{case}.lisp', 'ports/c/{case}.c', 'ports/rust/{case}.rs')))
SHARED = {'compare-languages.py', 'compare-tuples.py', 'harness/sbcl-timed-main.lisp',
          'ports/c/build.sh', 'ports/c/input.h', 'ports/rust/build.sh'}
FASTA_PIN = 'expected/perf/input.400000.fa.sha256'
PORTS = dict(zip(ARMS, ('Bender native AOT', 'Julia cold process (not julia-warm)',
                       'SBCL repository port', 'SBCL separately labeled best port',
                       'local C port', 'local Rust port')))
SCOPE = {
    'fasta':'Seed-42 LCG, no draws for ONE, continued state across TWO and THREE; buffering and slab reuse differ.',
    'binary-trees':'Stretch, long-lived and temporary build/check schedule; allocation identity and reclamation are distinct.',
    'mandelbrot':'Canonical grid and post-update escape test; equal PBM is not equal FP trajectory. Only reviewed dimensions.',
    'revcomp':'Canonical ASCII LF FASTA, IUPAC mapping and 60-column wrap; malformed inputs and I/O differ.',
    'k-nucleotide':'Full overlapping-window histograms, widths 1/2/3/4/6/12/18; key representations differ.',
    'regex-redux':'Canonical output agrees, but Bender count semantics differ on overlapping matches.',
    'nbody':'Five bodies, 10 pairs per step, same timestep/step count; printed energy is not bitwise state.',
    'spectralnorm':'Reciprocal-first matrix task, fixed iteration count; rounded norm is not bitwise reduction parity.',
    'fannkuch':'Full-copy permutation loop, count-down rotation and prefix reversal; oracle counts are not retired operations.',
}


def oracle(case):
    stem = f'expected/perf/{case}.{PERF[case] or 400000}'
    return stem + ('.sha256' if case in ('fasta','revcomp') else '.out')


def pins(path=PINS):
    expected = SHARED | {FASTA_PIN} | {oracle(case) for case in CASES} | {
        template.format(case=case) for template in SOURCES.values() for case in CASES}
    found = {}
    for line in path.read_text(encoding='utf-8').splitlines():
        if not line or line.startswith('#'):
            continue
        m = re.fullmatch(r'([0-9a-f]{64})  (\S+)', line)
        if not m or m[2] not in expected or m[2] in found:
            raise ValueError(f'invalid Game review pin: {line!r}')
        found[m[2]] = m[1]
    if found.keys() != expected:
        raise ValueError(f'missing Game review pins: {sorted(expected-found.keys())}')
    return found


def verify_sources(root=HERE, pinfile=PINS):
    inventory = pins(pinfile)
    for relative, digest in inventory.items():
        path = root/relative
        if not path.is_file() or path.resolve() != root.resolve()/relative or H(path) != digest:
            raise ValueError(f'Game review source/reference drift: {relative}')
    return inventory


def verify_stdin(path, root=HERE):
    verify_sources(root)
    digest = (root/FASTA_PIN).read_text(encoding='ascii').strip()
    if H(Path(path)) != digest:
        raise ValueError('Game review stdin digest mismatch')


def contract(case, arm):
    if case == 'regex-redux':
        return 'excluded-semantics', 'Stock Bender counts overlapping matches; this comparator counts consumed matches.'
    if (case,arm) == ('binary-trees','julia'):
        return 'excluded-distinct-allocation', 'The reviewed immutable Julia leaf can be reused; mutable Julia is a separate variant.'
    if (case,arm) == ('k-nucleotide','c'):
        return 'excluded-rules', 'The local C port uses its own hash table instead of a library or built-in one.'
    if arm == 'c' and case in ('mandelbrot','nbody','spectralnorm'):
        return 'separate-fp-variant', 'The reviewed linked C had fused operations; a different compiler or strict build needs its own review.'
    return 'logical-work', 'Canonical logical schedule only; not equal instruction, allocation, or bitwise work.'


def report(root=HERE, pinfile=PINS):
    inventory = verify_sources(root,pinfile)
    rows, counts = {}, Counter()
    for case in CASES:
        cells = {}
        for arm in ARMS[1:]:
            classification, reason = contract(case,arm)
            counts[classification] += 1
            cells[arm] = {'port':PORTS[arm], 'classification':classification, 'reason':reason}
        rows[case] = {'input':PERF[case] or 'verified FASTA 400000', 'oracle':oracle(case),
                      'logical_scope':SCOPE[case], 'comparators':cells}
    return {'authorship':'AI-authored', 'scope':'source-level advisory; no enrolled runtime, timings or wins',
            'historical_profile':'06abcc412 + CLZ candidate; cold Julia 1.13.4; SBCL 2.6.11 normal/best; Apple Clang 21; Rust 1.100.1',
            'source_reference_pins':len(inventory), 'classifications':dict(counts), 'rows':rows}


if __name__ == '__main__':
    print(json.dumps(report(), indent=2, allow_nan=False))

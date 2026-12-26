"""AI-authored Python port using the standard regex engine."""
import re
import sys

PATTERNS = (
    rb'agggtaaa|tttaccct', rb'[cgt]gggtaaa|tttaccc[acg]', rb'a[act]ggtaaa|tttacc[agt]t',
    rb'ag[act]gtaaa|tttac[agt]ct', rb'agg[act]taaa|ttta[agt]cct', rb'aggg[acg]aaa|ttt[cgt]ccct',
    rb'agggt[cgt]aa|tt[acg]accct', rb'agggta[cgt]a|t[acg]taccct', rb'agggtaa[cgt]|[acg]ttaccct',
)
REPLACEMENTS = (
    (rb'tHa[Nt]', b'<4>'), (rb'aND|caN|Ha[DS]|WaS', b'<3>'), (rb'a[NSt]|BY', b'<2>'),
    (rb'<[^>]*>', b'|'), (rb'\|[^|][^|]*\|', b'-'),
)


def main():
    raw = sys.stdin.buffer.read()
    bases = re.sub(rb'>[^\n]*\n|\n', b'', raw)
    for pattern in PATTERNS:
        print(pattern.decode('ascii'), sum(1 for _ in re.finditer(pattern, bases)))
    text = bases
    for pattern, replacement in REPLACEMENTS:
        text = re.sub(pattern, replacement, text)
    print(f'\n{len(raw)}\n{len(bases)}\n{len(text)}')


if __name__ == '__main__':
    main()

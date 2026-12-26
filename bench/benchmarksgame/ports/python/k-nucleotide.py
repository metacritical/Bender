"""AI-authored Python port of the overlapping k-mer histogram workload."""
import sys


def histogram(bases, width):
    counts = {}
    for index in range(len(bases) - width + 1):
        key = bases[index:index + width]
        counts[key] = counts.get(key, 0) + 1
    return counts


def main():
    parts = []
    active = False
    for line in sys.stdin:
        if line.startswith('>'):
            active = line.startswith('>THREE')
        elif active:
            parts.append(line.rstrip('\n'))
    bases = ''.join(parts).upper()
    for width in (1, 2):
        counts = histogram(bases, width)
        total = sum(counts.values())
        for key, count in sorted(counts.items(), key=lambda pair: (-pair[1], pair[0])):
            print(f'{key} {100 * (count / total):.3f}')
        print()
    for key in ('GGT', 'GGTA', 'GGTATT', 'GGTATTTTAATT', 'GGTATTTTAATTTATAGT'):
        print(f'{histogram(bases, len(key)).get(key, 0)}\t{key}')


if __name__ == '__main__':
    main()

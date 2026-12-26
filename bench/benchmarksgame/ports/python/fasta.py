"""AI-authored Python port of the Benchmarks Game FASTA generator."""
import sys

ALU = ('GGCCGGGCGCGGTGGCTCACGCCTGTAATCCCAGCACTTTGGGAGGCCGAGGCGGGCGGATCACCT'
       'GAGGTCAGGAGTTCGAGACCAGCCTGGCCAACATGGTGAAACCCCGTCTCTACTAAAAATACAAAA'
       'ATTAGCCGGGCGTGGTGGCGCGCGCCTGTAATCCCAGCTACTCGGGAGGCTGAGGCAGGAGAATCG'
       'CTTGAACCCGGGAGGCGGAGGTTGCAGTGAGCCGAGATCGCGCCACTGCACTCCAGCCTGGGCGAC'
       'AGAGCGAGACTCCGTCTCAAAAA')


def repeat_record(count):
    doubled, offset = ALU + ALU, 0
    while count:
        width = min(count, 60)
        print(doubled[offset:offset+width])
        offset = (offset + width) % len(ALU)
        count -= width


def random_record(count, seed, alphabet, probabilities):
    accumulated = 0.0
    thresholds = []
    for probability in probabilities:
        accumulated += probability
        thresholds.append(accumulated)
    while count:
        width = min(count, 60)
        line = []
        for _ in range(width):
            seed = (seed * 3877 + 29573) % 139968
            value = seed / 139968.0
            index = 0
            while index < len(thresholds) - 1 and value >= thresholds[index]:
                index += 1
            line.append(alphabet[index])
        print(''.join(line))
        count -= width
    return seed


def main():
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 1000
    print('>ONE Homo sapiens alu')
    repeat_record(2 * n)
    print('>TWO IUB ambiguity codes')
    seed = random_record(3 * n, 42, 'acgtBDHKMNRSVWY', [0.27, 0.12, 0.12, 0.27] + [0.02] * 11)
    print('>THREE Homo sapiens frequency')
    random_record(5 * n, seed, 'acgt', [0.3029549426680, 0.1979883004921, 0.1975473066391, 0.3015094502008])


if __name__ == '__main__':
    main()

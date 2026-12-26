"""AI-authored Python port of the FASTA reverse-complement workload."""
import sys

COMPLEMENT = bytes.maketrans(b'ACGTUMRWSYKVHDBNacgtumrwsykvhdbn', b'TGCAAKYWSRMBDHVNTGCAAKYWSRMBDHVN')


def write_bases(lines, output):
    bases = b''.join(lines).translate(COMPLEMENT)[::-1]
    for start in range(0, len(bases), 60):
        output.write(bases[start:start + 60] + b'\n')


def main():
    output = sys.stdout.buffer
    bases = []
    for line in sys.stdin.buffer:
        if line.startswith(b'>'):
            write_bases(bases, output)
            bases = []
            output.write(line)
        else:
            bases.append(line.rstrip(b'\n'))
    write_bases(bases, output)


if __name__ == '__main__':
    main()

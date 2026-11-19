# AI-authored (agent-generated) Python port of bench/benchmarksgame/mandelbrot.ben.
# Same algorithm, loop structure and floating-point operation order as the reference.
# Usage: python3 mandelbrot.py N
import sys

MAX_ITER = 50
LINE_BYTES_ALIGN = 8


def mandel_iter(cr, ci):
    zi = 0.0
    zr = 0.0
    i = 0
    while i < MAX_ITER:
        zr2 = zr * zr
        zi2 = zi * zi
        zi = 2.0 * (zr * zi) + ci
        zr = (zr2 - zi2) + cr
        if (zr * zr + zi * zi) > 4.0:
            break
        i += 1
    return i


def main():
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 200
    out = bytearray()
    out += b"P4\n"
    out += ("%d %d\n" % (n, n)).encode()
    for y in range(n):
        ci = (2.0 * y) / n - 1.0
        byte = 0
        bits = 0
        for x in range(n):
            cr = (2.0 * x) / n - 1.5
            byte = (byte << 1) & 0xFF
            if mandel_iter(cr, ci) == MAX_ITER:
                byte |= 1
            bits += 1
            if bits == 8:
                out.append(byte)
                byte = 0
                bits = 0
        if bits > 0:
            out.append((byte << (8 - bits)) & 0xFF)
    sys.stdout.buffer.write(bytes(out))
    sys.stdout.buffer.flush()


if __name__ == "__main__":
    main()

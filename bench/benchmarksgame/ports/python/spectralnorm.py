# AI-authored (agent-generated) Python port of bench/benchmarksgame/spectralnorm.ben.
# Same power-method loop structure and operation order as the reference.
# Usage: python3 spectralnorm.py N
import math
import sys


def A(i, j):
    t = i + j
    return 1.0 / ((t * (t + 1)) / 2 + i + 1)


def Au(n, v, w):
    for i in range(n):
        s = 0.0
        for j in range(n):
            s += A(i, j) * v[j]
        w[i] = s
    return w


def Atu(n, v, w):
    for i in range(n):
        s = 0.0
        for j in range(n):
            s += A(j, i) * v[j]
        w[i] = s
    return w


def AtAu(n, v, w, tmp):
    Au(n, v, tmp)
    Atu(n, tmp, w)
    return w


def main():
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 100
    u = [1.0] * n
    v = [0.0] * n
    tmp = [0.0] * n
    for _ in range(10):
        AtAu(n, u, v, tmp)
        AtAu(n, v, u, tmp)
    vBv = 0.0
    vv = 0.0
    for i in range(n):
        vBv += u[i] * v[i]
        vv += v[i] * v[i]
    print("%.9f" % math.sqrt(vBv / vv))


if __name__ == "__main__":
    main()

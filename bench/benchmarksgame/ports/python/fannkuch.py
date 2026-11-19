# AI-authored (agent-generated) Python port of bench/benchmarksgame/fannkuch.ben.
# Same count-down rotation driver, flip loop and sign-toggled checksum as the reference.
# Usage: python3 fannkuch.py N
import sys


def count_flips(q, perm):
    n = len(q)
    for i in range(n):
        q[i] = perm[i]
    flips = 0
    k = q[0]
    while k != 0:
        i = 0
        j = k
        while i < j:
            t = q[i]
            q[i] = q[j]
            q[j] = t
            i += 1
            j -= 1
        flips += 1
        k = q[0]
    return flips


def fannkuch_core(perm1, count, q, n, out):
    for i in range(n):
        perm1[i] = i
    maxflips = 0
    sign = 1
    checksum = 0.0
    r = n
    running = True
    while running:
        while r != 1:
            count[r - 1] = r
            r -= 1
        flips = count_flips(q, perm1)
        if flips > maxflips:
            maxflips = flips
        checksum += sign * flips
        gen = False
        while (not gen) and running:
            if r == n:
                out[0] = maxflips
                gen = True
                running = False
            else:
                p0 = perm1[0]
                i = 0
                while i < r:
                    perm1[i] = perm1[i + 1]
                    i += 1
                perm1[r] = p0
                count[r] = count[r] - 1
                if count[r] > 0:
                    gen = True
                else:
                    r += 1
        sign = -sign
    return checksum


def main():
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 7
    perm1 = [0] * n
    count = [0] * n
    q = [0] * n
    out = [0]
    checksum = fannkuch_core(perm1, count, q, n, out)
    # Bender prints the checksum as a number; a float-valued sum of ints
    # prints without a decimal point, so emit it as an integer.
    print(int(checksum))
    print("Pfannkuchen(%d) = %d" % (n, out[0]))


if __name__ == "__main__":
    main()

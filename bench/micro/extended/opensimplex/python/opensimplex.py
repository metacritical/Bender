"""AI-authored (agent-generated) Python translation of opensimplex/c/opensimplex.c, which is itself an
AI-authored implementation of Kurt Spencer's public-domain OpenSimplex noise algorithm
(https://gist.github.com/KdotJPG/b1270127455a94ac5d19).  Written fresh from that C file; no third-party
source is copied.  Workload: PASSES passes (seed = pass number) over a 1024x1024 grid at (x/64, y/64);
prints the grand total with 6 decimals.   Usage: opensimplex.py PASSES
"""
import sys

STRETCH = -0.211324865405187
SQUISH = 0.366025403784439
NORM = 47.0
GRAD = (5, 2, 2, 5, -5, 2, -2, 5, 5, -2, 2, -5, -5, -2, -2, -5)
M64 = (1 << 64) - 1
MUL, INC = 6364136223846793005, 1442695040888963407


def seed_perm(seed):
    src = list(range(256))
    perm = [0] * 256
    s = seed & M64
    for _ in range(3):
        s = (s * MUL + INC) & M64
    for i in range(255, -1, -1):
        s = (s * MUL + INC) & M64
        v = s - (1 << 64) if s >> 63 else s          # (int64_t)s
        v += 31
        n = i + 1
        r = abs(v) % n                               # C remainder truncates toward zero
        if v < 0:
            r = -r
        if r < 0:
            r += n
        perm[i] = src[r]
        src[r] = src[i]
    return perm


def make_noise(perm):
    def contrib(xi, yi, dx, dy):
        a = 2.0 - dx * dx - dy * dy
        if a <= 0:
            return 0.0
        g = perm[(perm[xi & 255] + yi) & 255] & 14
        a *= a
        return a * a * (GRAD[g] * dx + GRAD[g + 1] * dy)

    def noise2(x, y):
        so = (x + y) * STRETCH
        xs = x + so
        ys = y + so
        xb = int(xs // 1)
        yb = int(ys // 1)
        sq = (xb + yb) * SQUISH
        dx0 = x - (xb + sq)
        dy0 = y - (yb + sq)
        fx = xs - xb
        fy = ys - yb
        s = fx + fy
        v = 0.0
        v += contrib(xb + 1, yb, dx0 - 1 - SQUISH, dy0 - 0 - SQUISH)
        v += contrib(xb, yb + 1, dx0 - 0 - SQUISH, dy0 - 1 - SQUISH)
        if s <= 1:
            z = 1 - s
            if z > fx or z > fy:
                if fx > fy:
                    ex, ey, edx, edy = xb + 1, yb - 1, dx0 - 1, dy0 + 1
                else:
                    ex, ey, edx, edy = xb - 1, yb + 1, dx0 + 1, dy0 - 1
            else:
                ex, ey = xb + 1, yb + 1
                edx = dx0 - 1 - 2 * SQUISH
                edy = dy0 - 1 - 2 * SQUISH
        else:
            z = 2 - s
            if z < fx or z < fy:
                if fx > fy:
                    ex, ey, edx, edy = xb + 2, yb, dx0 - 2 - 2 * SQUISH, dy0 - 2 * SQUISH
                else:
                    ex, ey, edx, edy = xb, yb + 2, dx0 - 2 * SQUISH, dy0 - 2 - 2 * SQUISH
            else:
                ex, ey, edx, edy = xb, yb, dx0, dy0
            xb += 1
            yb += 1
            dx0 = dx0 - 1 - 2 * SQUISH
            dy0 = dy0 - 1 - 2 * SQUISH
        v += contrib(xb, yb, dx0, dy0)
        v += contrib(ex, ey, edx, edy)
        return v / NORM
    return noise2


def main():
    passes = int(sys.argv[1]) if len(sys.argv) > 1 else 1
    total = 0.0
    for p in range(passes):
        noise2 = make_noise(seed_perm(p))
        for y in range(1024):
            for x in range(1024):
                total += noise2(x / 64.0, y / 64.0)
    print("%.6f" % total)


main()

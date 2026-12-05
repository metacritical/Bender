# AI-authored (agent-generated) Python implementation of the OpenSimplex 2D noise benchmark
# (algorithm: OpenSimplex noise by Kurt Spencer, public domain
# https://gist.github.com/KdotJPG/b1270127455a94ac5d19).
# Usage: python opensimplex.py PASSES     -> prints sum, 6 decimals
import sys

STRETCH = -0.211324865405187
SQUISH = 0.366025403784439
NORM = 47.0
GRAD = (5, 2, 2, 5, -5, 2, -2, 5, 5, -2, 2, -5, -5, -2, -2, -5)
M64 = (1 << 64) - 1


def make_perm(seed):
    c1 = 0x5851F42D4C957F2D
    c2 = 0x14057B7EF767814F
    perm = [0] * 256
    source = list(range(256))
    s = seed & M64
    for _ in range(3):
        s = (s * c1 + c2) & M64
    for i in range(255, -1, -1):
        s = (s * c1 + c2) & M64
        sv = s - (1 << 64) if s >= (1 << 63) else s          # signed 64-bit
        t = (sv + 31)
        r = abs(t) % (i + 1)
        if t < 0:
            r = -r                                           # C/Java remainder
        if r < 0:
            r += i + 1
        perm[i] = source[r]
        source[r] = source[i]
    return perm


def make_eval(perm):
    def extrapolate(xsb, ysb, dx, dy):
        index = perm[(perm[xsb & 0xFF] + ysb) & 0xFF] & 0x0E
        return GRAD[index] * dx + GRAD[index + 1] * dy

    def ev(x, y):
        stretch_offset = (x + y) * STRETCH
        xs = x + stretch_offset
        ys = y + stretch_offset
        xsb = int(xs); xsb = xsb - 1 if xs < xsb else xsb
        ysb = int(ys); ysb = ysb - 1 if ys < ysb else ysb
        squish_offset = (xsb + ysb) * SQUISH
        xb = xsb + squish_offset
        yb = ysb + squish_offset
        xins = xs - xsb
        yins = ys - ysb
        in_sum = xins + yins
        dx0 = x - xb
        dy0 = y - yb
        value = 0.0
        dx1 = dx0 - 1 - SQUISH
        dy1 = dy0 - 0 - SQUISH
        attn1 = 2 - dx1 * dx1 - dy1 * dy1
        if attn1 > 0:
            attn1 *= attn1
            value += attn1 * attn1 * extrapolate(xsb + 1, ysb + 0, dx1, dy1)
        dx2 = dx0 - 0 - SQUISH
        dy2 = dy0 - 1 - SQUISH
        attn2 = 2 - dx2 * dx2 - dy2 * dy2
        if attn2 > 0:
            attn2 *= attn2
            value += attn2 * attn2 * extrapolate(xsb + 0, ysb + 1, dx2, dy2)
        if in_sum <= 1:
            zins = 1 - in_sum
            if zins > xins or zins > yins:
                if xins > yins:
                    xsv_ext = xsb + 1; ysv_ext = ysb - 1; dx_ext = dx0 - 1; dy_ext = dy0 + 1
                else:
                    xsv_ext = xsb - 1; ysv_ext = ysb + 1; dx_ext = dx0 + 1; dy_ext = dy0 - 1
            else:
                xsv_ext = xsb + 1; ysv_ext = ysb + 1
                dx_ext = dx0 - 1 - 2 * SQUISH
                dy_ext = dy0 - 1 - 2 * SQUISH
        else:
            zins = 2 - in_sum
            if zins < xins or zins < yins:
                if xins > yins:
                    xsv_ext = xsb + 2; ysv_ext = ysb + 0
                    dx_ext = dx0 - 2 - 2 * SQUISH
                    dy_ext = dy0 + 0 - 2 * SQUISH
                else:
                    xsv_ext = xsb + 0; ysv_ext = ysb + 2
                    dx_ext = dx0 + 0 - 2 * SQUISH
                    dy_ext = dy0 - 2 - 2 * SQUISH
            else:
                dx_ext = dx0; dy_ext = dy0; xsv_ext = xsb; ysv_ext = ysb
            xsb += 1
            ysb += 1
            dx0 = dx0 - 1 - 2 * SQUISH
            dy0 = dy0 - 1 - 2 * SQUISH
        attn0 = 2 - dx0 * dx0 - dy0 * dy0
        if attn0 > 0:
            attn0 *= attn0
            value += attn0 * attn0 * extrapolate(xsb, ysb, dx0, dy0)
        attn_ext = 2 - dx_ext * dx_ext - dy_ext * dy_ext
        if attn_ext > 0:
            attn_ext *= attn_ext
            value += attn_ext * attn_ext * extrapolate(xsv_ext, ysv_ext, dx_ext, dy_ext)
        return value / NORM
    return ev


def main():
    passes = int(sys.argv[1]) if len(sys.argv) > 1 else 1
    result = 0.0
    for p in range(passes):
        ev = make_eval(make_perm(p))
        for y in range(1024):
            sy = y / 64.0
            for x in range(1024):
                result += ev(x / 64.0, sy)
    print('%.6f' % result)


if __name__ == '__main__':
    main()

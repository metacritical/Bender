// AI-authored (agent-generated) Java translation of opensimplex/c/opensimplex.c, itself an AI-authored
// implementation of Kurt Spencer's public-domain OpenSimplex noise algorithm
// (https://gist.github.com/KdotJPG/b1270127455a94ac5d19).  Written fresh from that C file; no third-party
// source is copied.   Usage: app PASSES
final class app {
    static final double STRETCH = -0.211324865405187, SQUISH = 0.366025403784439, NORM = 47.0;
    static final int[] GRAD = {5, 2, 2, 5, -5, 2, -2, 5, 5, -2, 2, -5, -5, -2, -2, -5};
    static final int[] perm = new int[256];

    static void seedPerm(int seed) {
        int[] src = new int[256];
        for (int i = 0; i < 256; i++) src[i] = i;
        long s = seed;
        for (int k = 0; k < 3; k++) s = s * 6364136223846793005L + 1442695040888963407L;
        for (int i = 255; i >= 0; i--) {
            s = s * 6364136223846793005L + 1442695040888963407L;
            int r = (int) ((s + 31) % (i + 1));      // truncating remainder, like C
            if (r < 0) r += i + 1;
            perm[i] = src[r];
            src[r] = src[i];
        }
    }

    static double contrib(int xi, int yi, double dx, double dy) {
        double a = 2.0 - dx * dx - dy * dy;
        if (a <= 0) return 0.0;
        int g = perm[(perm[xi & 255] + yi) & 255] & 14;
        a *= a;
        return a * a * (GRAD[g] * dx + GRAD[g + 1] * dy);
    }

    static double noise2(double x, double y) {
        double so = (x + y) * STRETCH;
        double xs = x + so, ys = y + so;
        int xb = (int) Math.floor(xs), yb = (int) Math.floor(ys);
        double sq = (xb + yb) * SQUISH;
        double dx0 = x - (xb + sq), dy0 = y - (yb + sq);
        double fx = xs - xb, fy = ys - yb, sum = fx + fy;
        double v = 0;
        v += contrib(xb + 1, yb, dx0 - 1 - SQUISH, dy0 - 0 - SQUISH);
        v += contrib(xb, yb + 1, dx0 - 0 - SQUISH, dy0 - 1 - SQUISH);
        int ex, ey;
        double edx, edy;
        if (sum <= 1) {
            double z = 1 - sum;
            if (z > fx || z > fy) {
                if (fx > fy) { ex = xb + 1; ey = yb - 1; edx = dx0 - 1; edy = dy0 + 1; }
                else { ex = xb - 1; ey = yb + 1; edx = dx0 + 1; edy = dy0 - 1; }
            } else {
                ex = xb + 1; ey = yb + 1;
                edx = dx0 - 1 - 2 * SQUISH; edy = dy0 - 1 - 2 * SQUISH;
            }
        } else {
            double z = 2 - sum;
            if (z < fx || z < fy) {
                if (fx > fy) { ex = xb + 2; ey = yb; edx = dx0 - 2 - 2 * SQUISH; edy = dy0 - 2 * SQUISH; }
                else { ex = xb; ey = yb + 2; edx = dx0 - 2 * SQUISH; edy = dy0 - 2 - 2 * SQUISH; }
            } else {
                ex = xb; ey = yb; edx = dx0; edy = dy0;
            }
            xb += 1; yb += 1;
            dx0 = dx0 - 1 - 2 * SQUISH;
            dy0 = dy0 - 1 - 2 * SQUISH;
        }
        v += contrib(xb, yb, dx0, dy0);
        v += contrib(ex, ey, edx, edy);
        return v / NORM;
    }

    public static void main(String[] args) {
        int passes = args.length > 0 ? Integer.parseInt(args[0]) : 1;
        double total = 0.0;
        for (int p = 0; p < passes; p++) {
            seedPerm(p);
            for (int y = 0; y < 1024; y++)
                for (int x = 0; x < 1024; x++)
                    total += noise2(x / 64.0, y / 64.0);
        }
        System.out.println(String.format("%.6f", total));
    }
}

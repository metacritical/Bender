// AI-authored (agent-generated) Java translation of the sha256 benchmark workload (see sha256/c/sha256_main.c)
// with an explicit SHA-256 (FIPS 180-4) implementation (no java.security.MessageDigest).  Written for this
// suite; no third-party source copied.  Workload: for ROUNDS rounds, for each line of data.txt, append
// hex(sha256(line)) to allHash; print hex(sha256(all lines concatenated)) and hex(sha256(allHash)).
// Usage: app ROUNDS   (reads data.txt from the cwd)
import java.io.ByteArrayOutputStream;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.List;

final class app {
    static final int[] K = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };

    static void compress(int[] h, byte[] m, int off, int[] w) {
        for (int i = 0; i < 16; i++) {
            int j = off + 4 * i;
            w[i] = (m[j] & 0xff) << 24 | (m[j + 1] & 0xff) << 16 | (m[j + 2] & 0xff) << 8 | (m[j + 3] & 0xff);
        }
        for (int i = 16; i < 64; i++) {
            int x = w[i - 15], y = w[i - 2];
            int s0 = Integer.rotateRight(x, 7) ^ Integer.rotateRight(x, 18) ^ (x >>> 3);
            int s1 = Integer.rotateRight(y, 17) ^ Integer.rotateRight(y, 19) ^ (y >>> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        int a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; i++) {
            int s1 = Integer.rotateRight(e, 6) ^ Integer.rotateRight(e, 11) ^ Integer.rotateRight(e, 25);
            int ch = (e & f) ^ (~e & g);
            int t1 = hh + s1 + ch + K[i] + w[i];
            int s0 = Integer.rotateRight(a, 2) ^ Integer.rotateRight(a, 13) ^ Integer.rotateRight(a, 22);
            int maj = (a & b) ^ (a & c) ^ (b & c);
            int t2 = s0 + maj;
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }

    static final char[] HEX = "0123456789abcdef".toCharArray();

    /** Hash msg[0..len) and append the 64 hex digits to out. */
    static void sha256Hex(byte[] msg, int len, ByteArrayOutputStream out, int[] w) {
        int[] h = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
        int n = len / 64 * 64;
        for (int i = 0; i < n; i += 64) compress(h, msg, i, w);
        byte[] tail = new byte[128];
        int rem = len - n;
        System.arraycopy(msg, n, tail, 0, rem);
        tail[rem] = (byte) 0x80;
        int total = rem >= 56 ? 128 : 64;
        long bits = (long) len * 8;
        for (int i = 0; i < 8; i++) tail[total - 1 - i] = (byte) (bits >>> (8 * i));
        for (int i = 0; i < total; i += 64) compress(h, tail, i, w);
        for (int x : h) for (int s = 28; s >= 0; s -= 4) out.write(HEX[(x >>> s) & 15]);
    }

    public static void main(String[] args) throws Exception {
        int rounds = args.length > 0 ? Integer.parseInt(args[0]) : 2;
        byte[] text = Files.readAllBytes(Paths.get("data.txt"));
        List<byte[]> lines = new ArrayList<>();
        ByteArrayOutputStream joined = new ByteArrayOutputStream();
        int start = 0;
        for (int i = 0; i <= text.length; i++) {
            if (i == text.length || text[i] == '\n') {
                if (i > start) {
                    byte[] l = new byte[i - start];
                    System.arraycopy(text, start, l, 0, l.length);
                    lines.add(l);
                    joined.write(l, 0, l.length);
                }
                start = i + 1;
            }
        }
        int[] w = new int[64];
        ByteArrayOutputStream all = new ByteArrayOutputStream(rounds * lines.size() * 64);
        for (int r = 0; r < rounds; r++)
            for (byte[] l : lines) sha256Hex(l, l.length, all, w);
        ByteArrayOutputStream o = new ByteArrayOutputStream();
        byte[] j = joined.toByteArray();
        sha256Hex(j, j.length, o, w);
        o.write('\n');
        byte[] a = all.toByteArray();
        sha256Hex(a, a.length, o, w);
        o.write('\n');
        System.out.write(o.toByteArray(), 0, o.size());
        System.out.flush();
    }
}

// AI-authored translation (agent-generated, Claude Sonnet 5.5) of the JuliaLang
// microbenchmark c/perf.c into Zig. This is NOT an official JuliaLang port.
//
// Same algorithms, sizes, iteration counts, min-of-5 timing and output format
// ("zig,<name>,<ms>") as c/perf.c. Differences from the C original:
//   * RNG: std.Random.Xoshiro256 (uniform doubles, u32) and std.Random.floatNorm
//     (ziggurat) instead of dSFMT + randmtzig. Same distributions, different streams.
//   * BLAS: cblas_dgemm called through extern declarations against the same
//     Homebrew LP64 OpenBLAS (-lopenblas) as the C build.
//   * I/O, clock and malloc go through libc externs exactly like the C code.
//   * Build: zig build-exe -OReleaseFast. Zig's float mode is strict by default
//     (no fast-math), comparable to clang -O2 without -ffast-math.
const std = @import("std");

const Timeval = extern struct { sec: i64, usec: i32 };
extern fn gettimeofday(tv: *Timeval, tz: ?*anyopaque) c_int;
extern fn malloc(n: usize) ?*anyopaque;
extern fn calloc(n: usize, s: usize) ?*anyopaque;
extern fn free(p: ?*anyopaque) void;
extern fn fopen(path: [*:0]const u8, mode: [*:0]const u8) ?*anyopaque;
extern fn fclose(f: ?*anyopaque) c_int;
extern fn fprintf(f: ?*anyopaque, fmt: [*:0]const u8, ...) c_int;
extern fn printf(fmt: [*:0]const u8, ...) c_int;
extern fn snprintf(buf: [*]u8, n: usize, fmt: [*:0]const u8, ...) c_int;
extern fn cblas_dgemm(order: c_int, ta: c_int, tb: c_int, m: c_int, n: c_int, k: c_int, alpha: f64, a: [*]const f64, lda: c_int, b: [*]const f64, ldb: c_int, beta: f64, c: [*]f64, ldc: c_int) void;

const ColMajor: c_int = 102;
const NoTrans: c_int = 111;
const Trans: c_int = 112;
const NITER = 5;

var prng: std.Random.Xoshiro256 = undefined;

fn rnd() std.Random {
    return prng.random();
}

fn clockNow() f64 {
    var tv: Timeval = undefined;
    _ = gettimeofday(&tv, null);
    return @as(f64, @floatFromInt(tv.sec)) + @as(f64, @floatFromInt(tv.usec)) / 1.0e6;
}

fn myrand(n: usize) [*]f64 {
    const d: [*]f64 = @ptrCast(@alignCast(malloc(n * @sizeOf(f64)).?));
    const r = rnd();
    for (0..n) |i| d[i] = r.float(f64);
    return d;
}

fn fib(n: i32) i32 {
    return if (n < 2) n else fib(n - 1) + fib(n - 2);
}

fn parseInt(s: []const u8, base: i64) i64 {
    var n: i64 = 0;
    for (s) |c| {
        var d: i64 = 0;
        if (c >= '0' and c <= '9') {
            d = c - '0';
        } else if (c >= 'A' and c <= 'Z') {
            d = c - 'A' + 10;
        } else if (c >= 'a' and c <= 'z') {
            d = c - 'a' + 10;
        } else std.process.exit(255);
        if (base <= d) std.process.exit(255);
        n = n * base + d;
    }
    return n;
}

const Cx = struct { re: f64, im: f64 };

fn cabs2(z: Cx) f64 {
    return z.re * z.re + z.im * z.im;
}

fn mandel(z0: Cx) i32 {
    const maxiter = 80;
    var z = z0;
    const c = z0;
    var n: i32 = 0;
    while (n < maxiter) : (n += 1) {
        if (cabs2(z) > 4.0) return n;
        const nz = Cx{ .re = z.re * z.re - z.im * z.im + c.re, .im = z.re * z.im + z.im * z.re + c.im };
        z = nz;
    }
    return maxiter;
}

fn mandelperf() [*]i32 {
    const M: [*]i32 = @ptrCast(@alignCast(malloc(21 * 26 * @sizeOf(i32)).?));
    for (0..21) |i| {
        for (0..26) |j| {
            const re = (@as(f64, @floatFromInt(@as(i32, @intCast(j)) - 20))) / 10.0;
            const im = (@as(f64, @floatFromInt(@as(i32, @intCast(i)) - 10))) / 10.0;
            M[26 * i + j] = mandel(.{ .re = re, .im = im });
        }
    }
    return M;
}

fn quicksort(a: [*]f64, lo_in: i32, hi: i32) void {
    var lo = lo_in;
    var i = lo;
    var j = hi;
    while (i < hi) {
        const pivot = a[@intCast(@divTrunc(lo + hi, 2))];
        while (i <= j) {
            while (a[@intCast(i)] < pivot) i += 1;
            while (a[@intCast(j)] > pivot) j -= 1;
            if (i <= j) {
                const t = a[@intCast(i)];
                a[@intCast(i)] = a[@intCast(j)];
                a[@intCast(j)] = t;
                i += 1;
                j -= 1;
            }
        }
        if (lo < j) quicksort(a, lo, j);
        lo = i;
        j = hi;
    }
}

fn pisum() f64 {
    var sum: f64 = 0.0;
    const vsum: *volatile f64 = &sum;
    var j: i32 = 0;
    while (j < 500) : (j += 1) {
        var s: f64 = 0.0;
        var k: i32 = 1;
        while (k <= 10000) : (k += 1) {
            s += 1.0 / @as(f64, @floatFromInt(k * k));
        }
        vsum.* = s;
    }
    return vsum.*;
}

fn fillRandn(a: [*]f64, size: usize) void {
    const r = rnd();
    for (0..size) |i| a[i] = r.floatNorm(f64);
}

fn allocD(n: usize) [*]f64 {
    return @ptrCast(@alignCast(malloc(n * @sizeOf(f64)).?));
}

const Pair = struct { s1: f64, s2: f64 };

fn randmatstat(t: usize) Pair {
    const n: usize = 5;
    const ni: c_int = 5;
    const v: [*]f64 = @ptrCast(@alignCast(calloc(t, @sizeOf(f64)).?));
    const w: [*]f64 = @ptrCast(@alignCast(calloc(t, @sizeOf(f64)).?));
    const a = allocD(n * n);
    const b = allocD(n * n);
    const c = allocD(n * n);
    const d = allocD(n * n);
    const P = allocD(n * 4 * n);
    const Q = allocD(2 * n * 2 * n);
    const PtP1 = allocD(4 * n * 4 * n);
    const PtP2 = allocD(4 * n * 4 * n);
    const QtQ1 = allocD(2 * n * 2 * n);
    const QtQ2 = allocD(2 * n * 2 * n);
    for (0..t) |i| {
        fillRandn(a, n * n);
        fillRandn(b, n * n);
        fillRandn(c, n * n);
        fillRandn(d, n * n);
        @memcpy(P[0 * n * n ..][0 .. n * n], a[0 .. n * n]);
        @memcpy(P[1 * n * n ..][0 .. n * n], b[0 .. n * n]);
        @memcpy(P[2 * n * n ..][0 .. n * n], c[0 .. n * n]);
        @memcpy(P[3 * n * n ..][0 .. n * n], d[0 .. n * n]);
        for (0..n) |j| {
            for (0..n) |k| {
                Q[2 * n * j + k] = a[n * j + k];
                Q[2 * n * j + n + k] = b[n * j + k];
                Q[2 * n * (n + j) + k] = c[n * j + k];
                Q[2 * n * (n + j) + n + k] = d[n * j + k];
            }
        }
        cblas_dgemm(ColMajor, Trans, NoTrans, 4 * ni, 4 * ni, ni, 1.0, P, ni, P, ni, 0.0, PtP1, 4 * ni);
        cblas_dgemm(ColMajor, NoTrans, NoTrans, 4 * ni, 4 * ni, 4 * ni, 1.0, PtP1, 4 * ni, PtP1, 4 * ni, 0.0, PtP2, 4 * ni);
        cblas_dgemm(ColMajor, NoTrans, NoTrans, 4 * ni, 4 * ni, 4 * ni, 1.0, PtP2, 4 * ni, PtP2, 4 * ni, 0.0, PtP1, 4 * ni);
        for (0..4 * n) |j| v[i] += PtP1[(4 * n + 1) * j];
        cblas_dgemm(ColMajor, Trans, NoTrans, 2 * ni, 2 * ni, 2 * ni, 1.0, Q, 2 * ni, Q, 2 * ni, 0.0, QtQ1, 2 * ni);
        cblas_dgemm(ColMajor, NoTrans, NoTrans, 2 * ni, 2 * ni, 2 * ni, 1.0, QtQ1, 2 * ni, QtQ1, 2 * ni, 0.0, QtQ2, 2 * ni);
        cblas_dgemm(ColMajor, NoTrans, NoTrans, 2 * ni, 2 * ni, 2 * ni, 1.0, QtQ2, 2 * ni, QtQ2, 2 * ni, 0.0, QtQ1, 2 * ni);
        for (0..2 * n) |j| w[i] += QtQ1[(2 * n + 1) * j];
    }
    free(PtP1);
    free(PtP2);
    free(QtQ1);
    free(QtQ2);
    free(P);
    free(Q);
    free(a);
    free(b);
    free(c);
    free(d);
    var v1: f64 = 0.0;
    var v2: f64 = 0.0;
    var w1: f64 = 0.0;
    var w2: f64 = 0.0;
    for (0..t) |i| {
        v1 += v[i];
        v2 += v[i] * v[i];
        w1 += w[i];
        w2 += w[i] * w[i];
    }
    free(v);
    free(w);
    const tf: f64 = @floatFromInt(t);
    return .{
        .s1 = @sqrt((tf * (tf * v2 - v1 * v1)) / ((tf - 1) * v1 * v1)),
        .s2 = @sqrt((tf * (tf * w2 - w1 * w1)) / ((tf - 1) * w1 * w1)),
    };
}

fn randmatmul(n: usize) [*]f64 {
    const ni: c_int = @intCast(n);
    const A = myrand(n * n);
    const B = myrand(n * n);
    const C = allocD(n * n);
    cblas_dgemm(ColMajor, NoTrans, NoTrans, ni, ni, ni, 1.0, A, ni, B, ni, 0.0, C, ni);
    free(A);
    free(B);
    return C;
}

fn printfd(n: i64) void {
    const f = fopen("/dev/null", "w");
    var i: i64 = 0;
    while (i < n) : (i += 1) _ = fprintf(f, "%ld %ld\n", i, i + 1);
    _ = fclose(f);
}

fn printPerf(name: [*:0]const u8, t: f64) void {
    _ = printf("zig,%s,%.6f\n", name, t * 1000);
}

fn die(msg: []const u8) noreturn {
    std.debug.print("assertion failed: {s}\n", .{msg});
    std.process.exit(1);
}

pub fn main() void {
    prng = std.Random.Xoshiro256.init(0);
    var t: f64 = 0;
    var tmin: f64 = std.math.inf(f64);

    // fib(20)
    if (fib(20) != 6765) die("fib");
    var f: i32 = 0;
    var fibarg: i32 = 20;
    const vfibarg: *volatile i32 = &fibarg;
    for (0..NITER) |_| {
        t = clockNow();
        var j: i32 = 0;
        while (j < 1000) : (j += 1) f +%= fib(vfibarg.*);
        t = clockNow() - t;
        if (t < tmin) tmin = t;
    }
    printPerf("recursion_fibonacci", tmin / 1000);

    // parse_bin
    tmin = std.math.inf(f64);
    for (0..NITER) |_| {
        t = clockNow();
        var s: [11]u8 = undefined;
        var k: i32 = 0;
        while (k < 1000 * 100) : (k += 1) {
            const n: u32 = rnd().int(u32);
            const len: usize = @intCast(snprintf(&s, s.len, "%x", n));
            const m: u32 = @intCast(parseInt(s[0..len], 16));
            if (m != n) die("parse");
        }
        t = clockNow() - t;
        if (t < tmin) tmin = t;
    }
    printPerf("parse_integers", tmin / 100);

    // mandel
    var mandel_sum2: i32 = 0;
    tmin = std.math.inf(f64);
    for (0..NITER) |_| {
        t = clockNow();
        const M = mandelperf();
        t = clockNow() - t;
        var ms: i32 = 0;
        for (0..21 * 26) |k| ms += M[k];
        mandel_sum2 += ms;
        free(M);
        if (t < tmin) tmin = t;
    }
    if (mandel_sum2 != 14791 * NITER) { std.debug.print("{d}\n", .{mandel_sum2}); die("mandel"); }
    printPerf("userfunc_mandelbrot", tmin);

    // sort
    {
        const d = myrand(5000);
        quicksort(d, 0, 5000 - 1);
        for (1..5000) |k| if (!(d[k - 1] <= d[k])) die("sort");
        free(d);
    }
    tmin = std.math.inf(f64);
    for (0..NITER) |_| {
        t = clockNow();
        const d = myrand(5000);
        quicksort(d, 0, 5000 - 1);
        free(d);
        t = clockNow() - t;
        if (t < tmin) tmin = t;
    }
    printPerf("recursion_quicksort", tmin);

    // pi sum
    var pi: f64 = 0;
    tmin = std.math.inf(f64);
    for (0..NITER) |_| {
        t = clockNow();
        pi = pisum();
        t = clockNow() - t;
        if (t < tmin) tmin = t;
    }
    if (!(@abs(pi - 1.644834071848065) < 1e-12)) die("pisum");
    printPerf("iteration_pi_sum", tmin);

    // rand mat stat
    var r: Pair = undefined;
    tmin = std.math.inf(f64);
    for (0..NITER) |_| {
        t = clockNow();
        r = randmatstat(1000);
        t = clockNow() - t;
        if (t < tmin) tmin = t;
    }
    if (!(0.5 < r.s1 and r.s1 < 1.0 and 0.5 < r.s2 and r.s2 < 1.0)) die("randmatstat");
    printPerf("matrix_statistics", tmin);

    // rand mat mul
    tmin = std.math.inf(f64);
    for (0..NITER) |_| {
        t = clockNow();
        const C = randmatmul(1000);
        if (!(0 <= C[0])) die("matmul");
        free(C);
        t = clockNow() - t;
        if (t < tmin) tmin = t;
    }
    printPerf("matrix_multiply", tmin);

    // printfd
    tmin = std.math.inf(f64);
    for (0..NITER) |_| {
        t = clockNow();
        printfd(100000);
        t = clockNow() - t;
        if (t < tmin) tmin = t;
    }
    printPerf("print_to_file", tmin);
    if (f == -1) std.process.exit(2); // keep f live
}

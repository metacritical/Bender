// AI-authored (agent-generated) Zig translation of opensimplex/c/opensimplex.c, itself an AI-authored
// implementation of Kurt Spencer's public-domain OpenSimplex noise algorithm
// (https://gist.github.com/KdotJPG/b1270127455a94ac5d19).  Written fresh from that C file for the Zig 0.17
// std API; no third-party source is copied.   Usage: app PASSES
const std = @import("std");

const STRETCH: f64 = -0.211324865405187;
const SQUISH: f64 = 0.366025403784439;
const NORM: f64 = 47.0;
const GRAD = [16]i32{ 5, 2, 2, 5, -5, 2, -2, 5, 5, -2, 2, -5, -5, -2, -2, -5 };

var perm: [256]i32 = undefined;

fn seedPerm(seed: i64) void {
    var src: [256]i32 = undefined;
    for (0..256) |i| src[i] = @intCast(i);
    var s: u64 = @bitCast(seed);
    for (0..3) |_| s = s *% 6364136223846793005 +% 1442695040888963407;
    var i: i32 = 255;
    while (i >= 0) : (i -= 1) {
        s = s *% 6364136223846793005 +% 1442695040888963407;
        const sv: i64 = @bitCast(s);
        var r: i32 = @intCast(@rem(sv +% 31, @as(i64, i) + 1)); // truncating, like C
        if (r < 0) r += i + 1;
        perm[@intCast(i)] = src[@intCast(r)];
        src[@intCast(r)] = src[@intCast(i)];
    }
}

inline fn contrib(xi: i32, yi: i32, dx: f64, dy: f64) f64 {
    var a = 2.0 - dx * dx - dy * dy;
    if (a <= 0) return 0.0;
    const g: usize = @intCast(perm[@intCast((perm[@intCast(xi & 255)] + yi) & 255)] & 14);
    a *= a;
    return a * a * (@as(f64, @floatFromInt(GRAD[g])) * dx + @as(f64, @floatFromInt(GRAD[g + 1])) * dy);
}

fn noise2(x: f64, y: f64) f64 {
    const so = (x + y) * STRETCH;
    const xs = x + so;
    const ys = y + so;
    var xb: i32 = @intFromFloat(@floor(xs));
    var yb: i32 = @intFromFloat(@floor(ys));
    const sq = @as(f64, @floatFromInt(xb + yb)) * SQUISH;
    var dx0 = x - (@as(f64, @floatFromInt(xb)) + sq);
    var dy0 = y - (@as(f64, @floatFromInt(yb)) + sq);
    const fx = xs - @as(f64, @floatFromInt(xb));
    const fy = ys - @as(f64, @floatFromInt(yb));
    const sum = fx + fy;
    var v: f64 = 0;
    v += contrib(xb + 1, yb, dx0 - 1 - SQUISH, dy0 - 0 - SQUISH);
    v += contrib(xb, yb + 1, dx0 - 0 - SQUISH, dy0 - 1 - SQUISH);
    var ex: i32 = undefined;
    var ey: i32 = undefined;
    var edx: f64 = undefined;
    var edy: f64 = undefined;
    if (sum <= 1) {
        const z = 1 - sum;
        if (z > fx or z > fy) {
            if (fx > fy) {
                ex = xb + 1;
                ey = yb - 1;
                edx = dx0 - 1;
                edy = dy0 + 1;
            } else {
                ex = xb - 1;
                ey = yb + 1;
                edx = dx0 + 1;
                edy = dy0 - 1;
            }
        } else {
            ex = xb + 1;
            ey = yb + 1;
            edx = dx0 - 1 - 2 * SQUISH;
            edy = dy0 - 1 - 2 * SQUISH;
        }
    } else {
        const z = 2 - sum;
        if (z < fx or z < fy) {
            if (fx > fy) {
                ex = xb + 2;
                ey = yb;
                edx = dx0 - 2 - 2 * SQUISH;
                edy = dy0 - 2 * SQUISH;
            } else {
                ex = xb;
                ey = yb + 2;
                edx = dx0 - 2 * SQUISH;
                edy = dy0 - 2 - 2 * SQUISH;
            }
        } else {
            ex = xb;
            ey = yb;
            edx = dx0;
            edy = dy0;
        }
        xb += 1;
        yb += 1;
        dx0 = dx0 - 1 - 2 * SQUISH;
        dy0 = dy0 - 1 - 2 * SQUISH;
    }
    v += contrib(xb, yb, dx0, dy0);
    v += contrib(ex, ey, edx, edy);
    return v / NORM;
}

pub fn main(init: std.process.Init) !void {
    const args = try init.minimal.args.toSlice(init.arena.allocator());
    const passes: i64 = if (args.len > 1) try std.fmt.parseInt(i64, args[1], 10) else 1;
    var total: f64 = 0;
    var p: i64 = 0;
    while (p < passes) : (p += 1) {
        seedPerm(p);
        for (0..1024) |y| {
            for (0..1024) |x| {
                total += noise2(@as(f64, @floatFromInt(x)) / 64.0, @as(f64, @floatFromInt(y)) / 64.0);
            }
        }
    }
    var buf: [64]u8 = undefined;
    var w = std.Io.File.stdout().writerStreaming(init.io, &buf);
    try w.interface.print("{d:.6}\n", .{total});
    try w.interface.flush();
}

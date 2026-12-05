// Vendored from Programming-Language-Benchmarks (see SOURCE.txt); modified (AI-authored) only for the Zig 0.17 std API:
// process.Init args, Io stdout writer (std.io.getStdOut / process.args / argsAlloc no longer exist).
// From https://github.com/tiehuis/zig-benchmarks-game/blob/master/src/spectral-norm.zig

const std = @import("std");

var g_args: []const [:0]const u8 = &.{};
const ArgIt = struct {
    i: usize = 1,
    pub fn skip(_: *ArgIt) bool {
        return true;
    }
    pub fn next(s: *ArgIt) ?[:0]const u8 {
        if (s.i < g_args.len) {
            s.i += 1;
            return g_args[s.i - 1];
        }
        return null;
    }
};

const global_allocator = std.heap.c_allocator;

fn eval_a(i: usize, j: usize) f64 {
    return 1.0 / @as(f64, @floatFromInt((i + j) * (i + j + 1) / 2 + i + 1));
}

fn eval_a_times_u(comptime transpose: bool, au: []f64, u: []const f64) void {
    for (au) |*e| {
        e.* = 0;
    }

    var i: usize = 0;
    while (i < au.len) : (i += 1) {
        var j: usize = 0;
        var a: f64 = 0.0;
        while (j < au.len) : (j += 1) {
            if (transpose) {
                a += eval_a(j, i) * u[j];
            } else {
                a += eval_a(i, j) * u[j];
            }
        }
        au[i] = a;
    }
}

fn eval_ata_times_u(atau: []f64, u: []const f64, scratch: []f64) void {
    std.debug.assert(atau.len == u.len and u.len == scratch.len);

    eval_a_times_u(false, scratch, u);
    eval_a_times_u(true, atau, scratch);
}

pub fn main(init: std.process.Init) !void {
    g_args = try init.minimal.args.toSlice(init.arena.allocator());
    var obuf: [4096]u8 = undefined;
    var ow = std.Io.File.stdout().writerStreaming(init.io, &obuf);
    const stdout = &ow.interface;
    defer stdout.flush() catch {};
    const n = try get_n();

    const u = try global_allocator.alloc(f64, n);
    const v = try global_allocator.alloc(f64, n);
    const scratch = try global_allocator.alloc(f64, n);

    for (u) |*e| {
        e.* = 1;
    }

    var i: usize = 0;
    while (i < 10) : (i += 1) {
        eval_ata_times_u(v, u, scratch);
        eval_ata_times_u(u, v, scratch);
    }

    var vbv: f64 = 0;
    var vv: f64 = 0;

    var j: usize = 0;
    while (j < n) : (j += 1) {
        vbv += u[i] * v[i];
        vv += v[i] * v[i];
    }

    try stdout.print("{d:.9}\n", .{std.math.sqrt(vbv / vv)});
}

fn get_n() !usize {
    const args = g_args;
    if (args.len > 1) {
        return try std.fmt.parseInt(usize, args[1], 10);
    } else {
        return 100;
    }
}

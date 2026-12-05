// Vendored from Programming-Language-Benchmarks; modified (AI-authored) for the Zig 0.17 std API (process.Init, Io writer).
const std = @import("std");

const global_allocator = std.heap.c_allocator;

fn nsieve(io: std.Io, n: usize) !void {
    var count: usize = 0;
    var flags = try global_allocator.alloc(bool, n);
    @memset(flags, false);
    defer global_allocator.free(flags);
    var i: usize = 2;
    while (i < n) : (i += 1) {
        if (!flags[i]) {
            count += 1;
            var j: usize = i << 1;
            while (j < n) : (j += i) {
                flags[j] = true;
            }
        }
    }
    var buf: [128]u8 = undefined;
    var w = std.Io.File.stdout().writerStreaming(io, &buf);
    try w.interface.print("Primes up to {d:8} {d:8}\n", .{ n, count });
    try w.interface.flush();
}

pub fn main(init: std.process.Init) !void {
    const n = try get_n(init);
    var i: u6 = 0;
    while (i < 3) : (i += 1) {
        const base: usize = 10000;
        try nsieve(init.io, base << (n - i));
    }
}

fn get_n(init: std.process.Init) !u6 {
    const args = try init.minimal.args.toSlice(init.arena.allocator());
    if (args.len > 1) {
        return try std.fmt.parseInt(u6, args[1], 10);
    } else {
        return 4;
    }
}

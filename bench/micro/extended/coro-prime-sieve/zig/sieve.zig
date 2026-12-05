// AI-authored (agent-generated) Zig translation of the coro-prime-sieve benchmark (PLB's Python/Lua/Go versions:
// a daisy chain of generators/filters, one per prime found).  This replaces the vendored PLB Zig program, which
// is built on `async`/`suspend`/`resume`, removed from the Zig language (0.17 has none).  Each stage is a
// stackless generator object (source pointer, prime, counter) advanced by `next`, the same pull dataflow as the
// Lua coroutine / Python generator versions.   Usage: app N   (prints N primes)
const std = @import("std");

const Gen = struct {
    src: ?*Gen,
    prime: u32,
    cur: u32,

    fn next(g: *Gen) u32 {
        const src = g.src orelse {
            g.cur += 1;
            return g.cur - 1;
        };
        while (true) {
            const i = src.next();
            if (i % g.prime != 0) return i;
        }
    }
};

pub fn main(init: std.process.Init) !void {
    const a = init.arena.allocator();
    const args = try init.minimal.args.toSlice(a);
    const n: usize = if (args.len > 1) try std.fmt.parseInt(usize, args[1], 10) else 100;
    var buf: [4096]u8 = undefined;
    var w = std.Io.File.stdout().writerStreaming(init.io, &buf);
    var ch = try a.create(Gen);
    ch.* = .{ .src = null, .prime = 0, .cur = 2 };
    for (0..n) |_| {
        const prime = ch.next();
        try w.interface.print("{d}\n", .{prime});
        const f = try a.create(Gen);
        f.* = .{ .src = ch, .prime = prime, .cur = 0 };
        ch = f;
    }
    try w.interface.flush();
}

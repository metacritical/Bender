// Vendored from Programming-Language-Benchmarks (see SOURCE.txt); modified (AI-authored) only for the Zig 0.17 std API:
// process.Init args, Io stdout writer (std.io.getStdOut / process.args / argsAlloc no longer exist).
// From https://github.com/tiehuis/zig-benchmarks-game/blob/master/src/fannkuch-redux.zig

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

var buffer: [1024]u8 = undefined;
var fixed_allocator = std.heap.FixedBufferAllocator.init(buffer[0..]);
var allocator = fixed_allocator.allocator();

pub fn main(init: std.process.Init) !void {
    g_args = try init.minimal.args.toSlice(init.arena.allocator());
    var obuf: [4096]u8 = undefined;
    var ow = std.Io.File.stdout().writerStreaming(init.io, &obuf);
    const stdout = &ow.interface;
    defer stdout.flush() catch {};
    const n = try get_n();

    var perm = try allocator.alloc(usize, n);
    var perm1 = try allocator.alloc(usize, n);
    var count = try allocator.alloc(usize, n);

    var max_flips_count: usize = 0;
    var perm_count: usize = 0;
    var checksum: isize = 0;

    for (perm1, 0..) |*e, i| {
        e.* = i;
    }

    var r = n;
    loop: {
        while (true) {
            while (r != 1) : (r -= 1) {
                count[r - 1] = r;
            }

            for (perm, 0..) |_, i| {
                perm[i] = perm1[i];
            }

            var flips_count: usize = 0;

            while (true) {
                const k = perm[0];
                if (k == 0) {
                    break;
                }

                const k2 = (k + 1) >> 1;
                var i: usize = 0;
                while (i < k2) : (i += 1) {
                    std.mem.swap(usize, &perm[i], &perm[k - i]);
                }
                flips_count += 1;
            }

            max_flips_count = @max(max_flips_count, flips_count);
            if (perm_count % 2 == 0) {
                checksum += @intCast(flips_count);
            } else {
                checksum -= @intCast(flips_count);
            }

            while (true) : (r += 1) {
                if (r == n) {
                    break :loop;
                }

                const perm0 = perm1[0];
                var i: usize = 0;
                while (i < r) {
                    const j = i + 1;
                    perm1[i] = perm1[j];
                    i = j;
                }

                perm1[r] = perm0;
                count[r] -= 1;

                if (count[r] > 0) {
                    break;
                }
            }

            perm_count += 1;
        }
    }

    try stdout.print("{d}\nPfannkuchen({d}) = {d}\n", .{ checksum, n, max_flips_count });
}

fn get_n() !usize {
    const args = g_args;
    if (args.len > 1) {
        return try std.fmt.parseInt(usize, args[1], 10);
    } else {
        return 10;
    }
}

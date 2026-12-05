// AI-authored (agent-generated) Zig translation of the sha256 benchmark workload (see sha256/c/sha256_main.c)
// with an explicit SHA-256 (FIPS 180-4) implementation (no std.crypto).  Written for this suite against the
// Zig 0.17 std API; no third-party source copied.  Workload: for ROUNDS rounds, for each line of data.txt,
// append hex(sha256(line)) to allHash; print hex(sha256(all lines concatenated)) and hex(sha256(allHash)).
// Usage: app ROUNDS   (reads data.txt from the cwd)
const std = @import("std");

const K = [64]u32{
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

fn compress(h: *[8]u32, blk: []const u8) void {
    var w: [64]u32 = undefined;
    for (0..16) |i| w[i] = std.mem.readInt(u32, blk[4 * i ..][0..4], .big);
    for (16..64) |i| {
        const s0 = std.math.rotr(u32, w[i - 15], 7) ^ std.math.rotr(u32, w[i - 15], 18) ^ (w[i - 15] >> 3);
        const s1 = std.math.rotr(u32, w[i - 2], 17) ^ std.math.rotr(u32, w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] +% s0 +% w[i - 7] +% s1;
    }
    var a = h[0];
    var b = h[1];
    var c = h[2];
    var d = h[3];
    var e = h[4];
    var f = h[5];
    var g = h[6];
    var hh = h[7];
    for (0..64) |i| {
        const s1 = std.math.rotr(u32, e, 6) ^ std.math.rotr(u32, e, 11) ^ std.math.rotr(u32, e, 25);
        const ch = (e & f) ^ (~e & g);
        const t1 = hh +% s1 +% ch +% K[i] +% w[i];
        const s0 = std.math.rotr(u32, a, 2) ^ std.math.rotr(u32, a, 13) ^ std.math.rotr(u32, a, 22);
        const maj = (a & b) ^ (a & c) ^ (b & c);
        const t2 = s0 +% maj;
        hh = g;
        g = f;
        f = e;
        e = d +% t1;
        d = c;
        c = b;
        b = a;
        a = t1 +% t2;
    }
    h[0] +%= a;
    h[1] +%= b;
    h[2] +%= c;
    h[3] +%= d;
    h[4] +%= e;
    h[5] +%= f;
    h[6] +%= g;
    h[7] +%= hh;
}

fn sha256(msg: []const u8) [8]u32 {
    var h = [8]u32{ 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    const n = msg.len / 64 * 64;
    var i: usize = 0;
    while (i < n) : (i += 64) compress(&h, msg[i .. i + 64]);
    var tail: [128]u8 = @splat(0);
    const rem = msg.len - n;
    @memcpy(tail[0..rem], msg[n..]);
    tail[rem] = 0x80;
    const total: usize = if (rem >= 56) 128 else 64;
    std.mem.writeInt(u64, tail[total - 8 ..][0..8], @as(u64, msg.len) * 8, .big);
    compress(&h, tail[0..64]);
    if (total == 128) compress(&h, tail[64..128]);
    return h;
}

fn appendHex(list: *std.ArrayList(u8), gpa: std.mem.Allocator, h: [8]u32) !void {
    const digits = "0123456789abcdef";
    for (h) |x| {
        var sh: u5 = 28;
        while (true) {
            try list.append(gpa, digits[(x >> sh) & 15]);
            if (sh == 0) break;
            sh -= 4;
        }
    }
}

pub fn main(init: std.process.Init) !void {
    const gpa = init.gpa;
    const args = try init.minimal.args.toSlice(init.arena.allocator());
    const rounds: usize = if (args.len > 1) try std.fmt.parseInt(usize, args[1], 10) else 2;
    const text = try std.Io.Dir.cwd().readFileAlloc(init.io, "data.txt", gpa, .unlimited);
    defer gpa.free(text);

    var lines: std.ArrayList([]const u8) = .empty;
    defer lines.deinit(gpa);
    var joined: std.ArrayList(u8) = .empty;
    defer joined.deinit(gpa);
    var it = std.mem.splitScalar(u8, text, '\n');
    while (it.next()) |l| {
        if (l.len == 0) continue;
        try lines.append(gpa, l);
        try joined.appendSlice(gpa, l);
    }
    var all: std.ArrayList(u8) = .empty;
    defer all.deinit(gpa);
    try all.ensureTotalCapacity(gpa, rounds * lines.items.len * 64);
    for (0..rounds) |_| {
        for (lines.items) |l| try appendHex(&all, gpa, sha256(l));
    }
    var out: std.ArrayList(u8) = .empty;
    defer out.deinit(gpa);
    try appendHex(&out, gpa, sha256(joined.items));
    try out.append(gpa, '\n');
    try appendHex(&out, gpa, sha256(all.items));
    try out.append(gpa, '\n');
    var buf: [256]u8 = undefined;
    var w = std.Io.File.stdout().writerStreaming(init.io, &buf);
    try w.interface.writeAll(out.items);
    try w.interface.flush();
}

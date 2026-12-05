// AI-authored (agent-generated) Zig implementation of the json-serde benchmark (workload of PLB's
// bench/algorithm/json-serde programs; same structure as the Bender and C ports), written for the Zig
// 0.17 std API.  Own small RFC 8259 parser and compact serializer (not std.json).  Objects keep insertion
// order.  Numbers print as integers when integral and < 1e15, else the shortest of %.15g/%.16g/%.17g that
// round-trips (via C snprintf).  KNOWN NON-EQUIVALENCE: reference programs print md5 of the serialisations;
// this program prints the two serialisations (one per line) and the harness md5s them.
// Usage: app NAME N   (reads NAME.json from the cwd)
const std = @import("std");
extern "c" fn snprintf(buf: [*]u8, n: usize, fmt: [*:0]const u8, ...) c_int;
extern "c" fn strtod(s: [*:0]const u8, end: ?*?[*:0]u8) f64;

const Value = union(enum) {
    null,
    boolean: bool,
    number: f64,
    string: []const u8,
    array: []const *Value,
    object: Object,
};
const Object = struct { keys: []const []const u8, vals: []const *Value };

const Parser = struct {
    s: []const u8,
    i: usize = 0,
    a: std.mem.Allocator,

    fn ws(p: *Parser) void {
        while (p.i < p.s.len and (p.s[p.i] == ' ' or p.s[p.i] == '\n' or p.s[p.i] == '\r' or p.s[p.i] == '\t')) p.i += 1;
    }

    fn string(p: *Parser) ![]const u8 {
        p.i += 1;
        const start = p.i;
        while (p.s[p.i] != '"' and p.s[p.i] != '\\') p.i += 1;
        if (p.s[p.i] == '"') {
            p.i += 1;
            return p.s[start .. p.i - 1];
        }
        var buf: std.ArrayList(u8) = .empty;
        try buf.appendSlice(p.a, p.s[start..p.i]);
        while (true) {
            const ch = p.s[p.i];
            p.i += 1;
            if (ch == '"') return buf.items;
            if (ch != '\\') {
                try buf.append(p.a, ch);
                continue;
            }
            const e = p.s[p.i];
            p.i += 1;
            switch (e) {
                'n' => try buf.append(p.a, '\n'),
                't' => try buf.append(p.a, '\t'),
                'r' => try buf.append(p.a, '\r'),
                'b' => try buf.append(p.a, 8),
                'f' => try buf.append(p.a, 12),
                'u' => {
                    var cp = try std.fmt.parseInt(u21, p.s[p.i .. p.i + 4], 16);
                    p.i += 4;
                    if (cp >= 0xD800 and cp < 0xDC00 and p.s[p.i] == '\\' and p.s[p.i + 1] == 'u') {
                        const lo = try std.fmt.parseInt(u21, p.s[p.i + 2 .. p.i + 6], 16);
                        p.i += 6;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    var tmp: [4]u8 = undefined;
                    const n = try std.unicode.utf8Encode(cp, &tmp);
                    try buf.appendSlice(p.a, tmp[0..n]);
                },
                else => try buf.append(p.a, e),
            }
        }
    }

    fn value(p: *Parser) anyerror!*Value {
        p.ws();
        const v = try p.a.create(Value);
        const ch = p.s[p.i];
        switch (ch) {
            '{' => {
                var keys: std.ArrayList([]const u8) = .empty;
                var vals: std.ArrayList(*Value) = .empty;
                p.i += 1;
                p.ws();
                if (p.s[p.i] == '}') {
                    p.i += 1;
                } else while (true) {
                    p.ws();
                    try keys.append(p.a, try p.string());
                    p.ws();
                    p.i += 1; // ':'
                    try vals.append(p.a, try p.value());
                    p.ws();
                    const d = p.s[p.i];
                    p.i += 1;
                    if (d != ',') break;
                }
                v.* = .{ .object = .{ .keys = keys.items, .vals = vals.items } };
            },
            '[' => {
                var items: std.ArrayList(*Value) = .empty;
                p.i += 1;
                p.ws();
                if (p.s[p.i] == ']') {
                    p.i += 1;
                } else while (true) {
                    try items.append(p.a, try p.value());
                    p.ws();
                    const d = p.s[p.i];
                    p.i += 1;
                    if (d != ',') break;
                }
                v.* = .{ .array = items.items };
            },
            '"' => v.* = .{ .string = try p.string() },
            't' => {
                p.i += 4;
                v.* = .{ .boolean = true };
            },
            'f' => {
                p.i += 5;
                v.* = .{ .boolean = false };
            },
            'n' => {
                p.i += 4;
                v.* = .null;
            },
            else => {
                const start = p.i;
                while (p.i < p.s.len and (std.ascii.isDigit(p.s[p.i]) or p.s[p.i] == '-' or p.s[p.i] == '+' or p.s[p.i] == '.' or p.s[p.i] == 'e' or p.s[p.i] == 'E')) p.i += 1;
                v.* = .{ .number = try std.fmt.parseFloat(f64, p.s[start..p.i]) };
            },
        }
        return v;
    }
};

const Out = struct {
    list: std.ArrayList(u8) = .empty,
    a: std.mem.Allocator,

    fn str(o: *Out, s: []const u8) !void {
        try o.list.append(o.a, '"');
        for (s) |ch| switch (ch) {
            '"' => try o.list.appendSlice(o.a, "\\\""),
            '\\' => try o.list.appendSlice(o.a, "\\\\"),
            '\n' => try o.list.appendSlice(o.a, "\\n"),
            '\t' => try o.list.appendSlice(o.a, "\\t"),
            '\r' => try o.list.appendSlice(o.a, "\\r"),
            else => if (ch < 32) {
                var t: [8]u8 = undefined;
                try o.list.appendSlice(o.a, try std.fmt.bufPrint(&t, "\\u{x:0>4}", .{ch}));
            } else try o.list.append(o.a, ch),
        };
        try o.list.append(o.a, '"');
    }

    fn num(o: *Out, x: f64) !void {
        var t: [40]u8 = undefined;
        if (x == @floor(x) and @abs(x) < 1e15) {
            try o.list.appendSlice(o.a, try std.fmt.bufPrint(&t, "{d}", .{@as(i64, @intFromFloat(x))}));
            return;
        }
        var k: usize = @intCast(snprintf(&t, t.len, "%.15g", x));
        if (strtod(@ptrCast(&t), null) != x) k = @intCast(snprintf(&t, t.len, "%.16g", x));
        if (strtod(@ptrCast(&t), null) != x) k = @intCast(snprintf(&t, t.len, "%.17g", x));
        try o.list.appendSlice(o.a, t[0..k]);
    }

    fn ser(o: *Out, v: *const Value) anyerror!void {
        switch (v.*) {
            .null => try o.list.appendSlice(o.a, "null"),
            .boolean => |b| try o.list.appendSlice(o.a, if (b) "true" else "false"),
            .number => |x| try o.num(x),
            .string => |s| try o.str(s),
            .array => |items| {
                try o.list.append(o.a, '[');
                for (items, 0..) |it, i| {
                    if (i > 0) try o.list.append(o.a, ',');
                    try o.ser(it);
                }
                try o.list.append(o.a, ']');
            },
            .object => |ob| {
                try o.list.append(o.a, '{');
                for (ob.keys, ob.vals, 0..) |k, val, i| {
                    if (i > 0) try o.list.append(o.a, ',');
                    try o.str(k);
                    try o.list.append(o.a, ':');
                    try o.ser(val);
                }
                try o.list.append(o.a, '}');
            },
        }
    }
};

pub fn main(init: std.process.Init) !void {
    const a = init.arena.allocator();
    const args = try init.minimal.args.toSlice(a);
    const name = if (args.len > 1) args[1] else "sample";
    const n: usize = if (args.len > 2) try std.fmt.parseInt(usize, args[2], 10) else 10;
    const path = try std.fmt.allocPrint(a, "{s}.json", .{name});
    const text = try std.Io.Dir.cwd().readFileAlloc(init.io, path, a, .unlimited);

    var buf: [4096]u8 = undefined;
    var w = std.Io.File.stdout().writerStreaming(init.io, &buf);

    var p = Parser{ .s = text, .a = a };
    const data = try p.value();
    var out = Out{ .a = a };
    try out.ser(data);
    try out.list.append(a, '\n');
    try w.interface.writeAll(out.list.items);

    var items: std.ArrayList(*Value) = .empty;
    for (0..n) |_| {
        var q = Parser{ .s = text, .a = a };
        try items.append(a, try q.value());
    }
    const list = try a.create(Value);
    list.* = .{ .array = items.items };
    out.list.clearRetainingCapacity();
    try out.ser(list);
    try out.list.append(a, '\n');
    try w.interface.writeAll(out.list.items);
    try w.interface.flush();
}

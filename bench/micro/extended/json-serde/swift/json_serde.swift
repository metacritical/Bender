// AI-authored (agent-generated) Swift implementation of the json-serde benchmark (workload of PLB's
// bench/algorithm/json-serde programs; same structure as the Bender and C ports).  Own small RFC 8259 parser and
// compact serializer (not JSONSerialization/Codable).  Objects keep insertion order.  Numbers print as integers
// when integral and < 1e15, else the shortest of %.15g/%.16g/%.17g that round-trips.  KNOWN NON-EQUIVALENCE:
// reference programs print md5 of the serialisations; this program prints the two serialisations (one per
// line) and the harness md5s them.   Usage: app NAME N   (reads NAME.json from the cwd)
import Foundation

enum Value {
    case null
    case bool(Bool)
    case num(Double)
    case str(String)
    case arr([Value])
    case obj([String], [Value])
}

struct Parser {
    let s: [UInt8]
    var i = 0
    init(_ s: [UInt8]) { self.s = s }

    mutating func ws() {
        while i < s.count, s[i] == 32 || s[i] == 10 || s[i] == 13 || s[i] == 9 { i += 1 }
    }

    mutating func string() -> String {
        i += 1
        let start = i
        while s[i] != 34 && s[i] != 92 { i += 1 }
        if s[i] == 34 {
            i += 1
            return String(decoding: s[start..<(i - 1)], as: UTF8.self)
        }
        var buf = Array(s[start..<i])
        while true {
            let c = s[i]; i += 1
            if c == 34 { return String(decoding: buf, as: UTF8.self) }
            if c != 92 { buf.append(c); continue }
            let e = s[i]; i += 1
            switch e {
            case 110: buf.append(10)
            case 116: buf.append(9)
            case 114: buf.append(13)
            case 98: buf.append(8)
            case 102: buf.append(12)
            case 117:
                var cp = UInt32(String(decoding: s[i..<(i + 4)], as: UTF8.self), radix: 16)!
                i += 4
                if cp >= 0xD800 && cp < 0xDC00 && s[i] == 92 && s[i + 1] == 117 {
                    let lo = UInt32(String(decoding: s[(i + 2)..<(i + 6)], as: UTF8.self), radix: 16)!
                    i += 6
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00)
                }
                buf.append(contentsOf: Array(String(Character(Unicode.Scalar(cp)!)).utf8))
            default: buf.append(e)
            }
        }
    }

    mutating func value() -> Value {
        ws()
        let c = s[i]
        switch c {
        case 123:
            var keys: [String] = [], vals: [Value] = []
            i += 1; ws()
            if s[i] == 125 { i += 1; return .obj(keys, vals) }
            while true {
                ws()
                keys.append(string())
                ws(); i += 1
                vals.append(value())
                ws()
                let d = s[i]; i += 1
                if d != 44 { return .obj(keys, vals) }
            }
        case 91:
            var items: [Value] = []
            i += 1; ws()
            if s[i] == 93 { i += 1; return .arr(items) }
            while true {
                items.append(value())
                ws()
                let d = s[i]; i += 1
                if d != 44 { return .arr(items) }
            }
        case 34: return .str(string())
        case 116: i += 4; return .bool(true)
        case 102: i += 5; return .bool(false)
        case 110: i += 4; return .null
        default:
            let start = i
            while i < s.count, (s[i] >= 48 && s[i] <= 57) || s[i] == 45 || s[i] == 43 || s[i] == 46 || s[i] == 101 || s[i] == 69 { i += 1 }
            return .num(Double(String(decoding: s[start..<i], as: UTF8.self))!)
        }
    }
}

func putString(_ o: inout [UInt8], _ str: String) {
    o.append(34)
    for c in str.utf8 {
        switch c {
        case 34: o.append(contentsOf: [92, 34])
        case 92: o.append(contentsOf: [92, 92])
        case 10: o.append(contentsOf: [92, 110])
        case 9: o.append(contentsOf: [92, 116])
        case 13: o.append(contentsOf: [92, 114])
        case 0..<32: o.append(contentsOf: Array(String(format: "\\u%04x", Int(c)).utf8))
        default: o.append(c)
        }
    }
    o.append(34)
}

func putNumber(_ o: inout [UInt8], _ x: Double) {
    if x == x.rounded(.down) && abs(x) < 1e15 {
        o.append(contentsOf: Array(String(Int64(x)).utf8))
        return
    }
    var r = String(format: "%.15g", x)
    if Double(r)! != x { r = String(format: "%.16g", x) }
    if Double(r)! != x { r = String(format: "%.17g", x) }
    o.append(contentsOf: Array(r.utf8))
}

func ser(_ o: inout [UInt8], _ v: Value) {
    switch v {
    case .null: o.append(contentsOf: Array("null".utf8))
    case .bool(let b): o.append(contentsOf: Array((b ? "true" : "false").utf8))
    case .num(let x): putNumber(&o, x)
    case .str(let s): putString(&o, s)
    case .arr(let items):
        o.append(91)
        for (k, it) in items.enumerated() {
            if k > 0 { o.append(44) }
            ser(&o, it)
        }
        o.append(93)
    case .obj(let keys, let vals):
        o.append(123)
        for k in 0..<keys.count {
            if k > 0 { o.append(44) }
            putString(&o, keys[k])
            o.append(58)
            ser(&o, vals[k])
        }
        o.append(125)
    }
}

let args = CommandLine.arguments
let name = args.count > 1 ? args[1] : "sample"
let n = args.count > 2 ? Int(args[2]) ?? 10 : 10
let text = [UInt8](try! Data(contentsOf: URL(fileURLWithPath: name + ".json")))
var p0 = Parser(text)
var out: [UInt8] = []
ser(&out, p0.value())
out.append(10)
FileHandle.standardOutput.write(Data(out))
var list: [Value] = []
for _ in 0..<n {
    var q = Parser(text)
    list.append(q.value())
}
out.removeAll(keepingCapacity: true)
ser(&out, .arr(list))
out.append(10)
FileHandle.standardOutput.write(Data(out))

// AI-authored (agent-generated) Swift translation of the sha256 benchmark workload (see sha256/c/sha256_main.c)
// with an explicit SHA-256 (FIPS 180-4) implementation (no CryptoKit/CommonCrypto).  Written for this suite; no
// third-party source copied.  Workload: for ROUNDS rounds, for each line of data.txt, append hex(sha256(line))
// to allHash; print hex(sha256(all lines concatenated)) and hex(sha256(allHash)).
// Usage: app ROUNDS   (reads data.txt from the cwd)
import Foundation

let K: [UInt32] = [
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
]

@inline(__always) func rotr(_ x: UInt32, _ n: UInt32) -> UInt32 { (x >> n) | (x << (32 - n)) }

func compress(_ h: inout [UInt32], _ m: UnsafePointer<UInt8>, _ w: inout [UInt32]) {
    for i in 0..<16 {
        w[i] = UInt32(m[4 * i]) << 24 | UInt32(m[4 * i + 1]) << 16 | UInt32(m[4 * i + 2]) << 8 | UInt32(m[4 * i + 3])
    }
    for i in 16..<64 {
        let x = w[i - 15], y = w[i - 2]
        let s0 = rotr(x, 7) ^ rotr(x, 18) ^ (x >> 3)
        let s1 = rotr(y, 17) ^ rotr(y, 19) ^ (y >> 10)
        w[i] = w[i - 16] &+ s0 &+ w[i - 7] &+ s1
    }
    var a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7]
    for i in 0..<64 {
        let s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)
        let ch = (e & f) ^ (~e & g)
        let t1 = hh &+ s1 &+ ch &+ K[i] &+ w[i]
        let s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)
        let maj = (a & b) ^ (a & c) ^ (b & c)
        let t2 = s0 &+ maj
        hh = g; g = f; f = e; e = d &+ t1; d = c; c = b; b = a; a = t1 &+ t2
    }
    h[0] = h[0] &+ a; h[1] = h[1] &+ b; h[2] = h[2] &+ c; h[3] = h[3] &+ d
    h[4] = h[4] &+ e; h[5] = h[5] &+ f; h[6] = h[6] &+ g; h[7] = h[7] &+ hh
}

let hexDigits: [UInt8] = Array("0123456789abcdef".utf8)

func sha256Hex(_ msg: [UInt8], into out: inout [UInt8], _ w: inout [UInt32]) {
    var h: [UInt32] = [0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19]
    let n = msg.count / 64 * 64
    msg.withUnsafeBufferPointer { p in
        var i = 0
        while i < n { compress(&h, p.baseAddress! + i, &w); i += 64 }
    }
    var tail = [UInt8](repeating: 0, count: 128)
    let rem = msg.count - n
    for i in 0..<rem { tail[i] = msg[n + i] }
    tail[rem] = 0x80
    let total = rem >= 56 ? 128 : 64
    let bits = UInt64(msg.count) * 8
    for i in 0..<8 { tail[total - 1 - i] = UInt8(truncatingIfNeeded: bits >> UInt64(8 * i)) }
    tail.withUnsafeBufferPointer { p in
        var i = 0
        while i < total { compress(&h, p.baseAddress! + i, &w); i += 64 }
    }
    for x in h {
        var s = 28
        while s >= 0 { out.append(hexDigits[Int((x >> UInt32(s)) & 15)]); s -= 4 }
    }
}

let rounds = CommandLine.arguments.count > 1 ? Int(CommandLine.arguments[1]) ?? 2 : 2
let text = [UInt8](try! Data(contentsOf: URL(fileURLWithPath: "data.txt")))
var lines: [[UInt8]] = []
var joined: [UInt8] = []
for l in text.split(separator: 10, omittingEmptySubsequences: true) {
    lines.append(Array(l))
    joined.append(contentsOf: l)
}
var w = [UInt32](repeating: 0, count: 64)
var all: [UInt8] = []
all.reserveCapacity(rounds * lines.count * 64)
for _ in 0..<rounds {
    for l in lines { sha256Hex(l, into: &all, &w) }
}
var out: [UInt8] = []
sha256Hex(joined, into: &out, &w)
out.append(10)
sha256Hex(all, into: &out, &w)
out.append(10)
FileHandle.standardOutput.write(Data(out))

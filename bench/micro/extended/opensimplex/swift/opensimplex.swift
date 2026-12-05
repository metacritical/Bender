// AI-authored (agent-generated) Swift translation of opensimplex/c/opensimplex.c, itself an AI-authored
// implementation of Kurt Spencer's public-domain OpenSimplex noise algorithm
// (https://gist.github.com/KdotJPG/b1270127455a94ac5d19).  Written fresh from that C file; no third-party
// source is copied.   Usage: app PASSES
import Foundation

let STRETCH = -0.211324865405187
let SQUISH = 0.366025403784439
let NORM = 47.0
let GRAD: [Int] = [5, 2, 2, 5, -5, 2, -2, 5, 5, -2, 2, -5, -5, -2, -2, -5]
var perm = [Int](repeating: 0, count: 256)

func seedPerm(_ seed: Int) {
    var src = Array(0..<256)
    var s = UInt64(bitPattern: Int64(seed))
    for _ in 0..<3 { s = s &* 6364136223846793005 &+ 1442695040888963407 }
    for i in stride(from: 255, through: 0, by: -1) {
        s = s &* 6364136223846793005 &+ 1442695040888963407
        var r = Int((Int64(bitPattern: s) &+ 31) % Int64(i + 1))   // truncating, like C
        if r < 0 { r += i + 1 }
        perm[i] = src[r]
        src[r] = src[i]
    }
}

@inline(__always) func contrib(_ xi: Int, _ yi: Int, _ dx: Double, _ dy: Double) -> Double {
    var a = 2.0 - dx * dx - dy * dy
    if a <= 0 { return 0.0 }
    let g = perm[(perm[xi & 255] + yi) & 255] & 14
    a *= a
    return a * a * (Double(GRAD[g]) * dx + Double(GRAD[g + 1]) * dy)
}

func noise2(_ x: Double, _ y: Double) -> Double {
    let so = (x + y) * STRETCH
    let xs = x + so, ys = y + so
    var xb = Int(xs.rounded(.down)), yb = Int(ys.rounded(.down))
    let sq = Double(xb + yb) * SQUISH
    var dx0 = x - (Double(xb) + sq), dy0 = y - (Double(yb) + sq)
    let fx = xs - Double(xb), fy = ys - Double(yb), sum = fx + fy
    var v = 0.0
    v += contrib(xb + 1, yb, dx0 - 1 - SQUISH, dy0 - 0 - SQUISH)
    v += contrib(xb, yb + 1, dx0 - 0 - SQUISH, dy0 - 1 - SQUISH)
    var ex: Int, ey: Int
    var edx: Double, edy: Double
    if sum <= 1 {
        let z = 1 - sum
        if z > fx || z > fy {
            if fx > fy { ex = xb + 1; ey = yb - 1; edx = dx0 - 1; edy = dy0 + 1 }
            else { ex = xb - 1; ey = yb + 1; edx = dx0 + 1; edy = dy0 - 1 }
        } else {
            ex = xb + 1; ey = yb + 1
            edx = dx0 - 1 - 2 * SQUISH; edy = dy0 - 1 - 2 * SQUISH
        }
    } else {
        let z = 2 - sum
        if z < fx || z < fy {
            if fx > fy { ex = xb + 2; ey = yb; edx = dx0 - 2 - 2 * SQUISH; edy = dy0 - 2 * SQUISH }
            else { ex = xb; ey = yb + 2; edx = dx0 - 2 * SQUISH; edy = dy0 - 2 - 2 * SQUISH }
        } else {
            ex = xb; ey = yb; edx = dx0; edy = dy0
        }
        xb += 1; yb += 1
        dx0 = dx0 - 1 - 2 * SQUISH
        dy0 = dy0 - 1 - 2 * SQUISH
    }
    v += contrib(xb, yb, dx0, dy0)
    v += contrib(ex, ey, edx, edy)
    return v / NORM
}

let passes = CommandLine.arguments.count > 1 ? Int(CommandLine.arguments[1]) ?? 1 : 1
var total = 0.0
for p in 0..<passes {
    seedPerm(p)
    for y in 0..<1024 {
        for x in 0..<1024 {
            total += noise2(Double(x) / 64.0, Double(y) / 64.0)
        }
    }
}
print(String(format: "%.6f", total))

// AI-authored (agent-generated) Swift translation of the spectral-norm benchmark (algorithm of the Computer
// Language Benchmarks Game, as in PLB's spectral-norm/3.c: 10 iterations of AtA applied to u, vBv/vv).  Single
// threaded.   Usage: app N
import Foundation

@inline(__always) func A(_ i: Int, _ j: Int) -> Double { Double((i + j) * (i + j + 1) / 2 + i + 1) }

func multAv(_ v: UnsafeMutablePointer<Double>, _ out: UnsafeMutablePointer<Double>, _ n: Int) {
    for i in 0..<n {
        var sum = 0.0
        for j in 0..<n { sum += v[j] / A(i, j) }
        out[i] = sum
    }
}

func multAtv(_ v: UnsafeMutablePointer<Double>, _ out: UnsafeMutablePointer<Double>, _ n: Int) {
    for i in 0..<n {
        var sum = 0.0
        for j in 0..<n { sum += v[j] / A(j, i) }
        out[i] = sum
    }
}

let n = CommandLine.arguments.count > 1 ? Int(CommandLine.arguments[1]) ?? 100 : 100
let u = UnsafeMutablePointer<Double>.allocate(capacity: n)
let v = UnsafeMutablePointer<Double>.allocate(capacity: n)
let tmp = UnsafeMutablePointer<Double>.allocate(capacity: n)
u.initialize(repeating: 1.0, count: n)
v.initialize(repeating: 0.0, count: n)
tmp.initialize(repeating: 0.0, count: n)
for _ in 0..<10 {
    multAv(u, tmp, n); multAtv(tmp, v, n)
    multAv(v, tmp, n); multAtv(tmp, u, n)
}
var vBv = 0.0, vv = 0.0
for i in 0..<n {
    vBv += u[i] * v[i]
    vv += v[i] * v[i]
}
print(String(format: "%0.9f", (vBv / vv).squareRoot()))

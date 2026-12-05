// AI-authored (agent-generated) Swift translation of nsieve (the Computer Language Benchmarks Game sieve of
// Eratosthenes; algorithm and output as PLB's nsieve/1.c).  Usage: app M  (sieves 10000<<M, <<(M-1), <<(M-2))
import Foundation

func nsieve(_ m: Int) {
    var flags = [Bool](repeating: true, count: m)
    var count = 0
    var i = 2
    while i < m {
        if flags[i] {
            count += 1
            var j = i << 1
            while j < m {
                flags[j] = false
                j += i
            }
        }
        i += 1
    }
    print(String(format: "Primes up to %8d %8d", m, count))
}

let m = CommandLine.arguments.count > 1 ? Int(CommandLine.arguments[1]) ?? 4 : 4
for i in 0..<3 { nsieve(10000 << (m - i)) }

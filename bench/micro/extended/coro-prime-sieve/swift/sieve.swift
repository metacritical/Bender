// AI-authored (agent-generated) Swift translation of the coro-prime-sieve benchmark (PLB's Python/Lua/Go
// versions: a daisy chain of generators/filters, one per prime found).  Idiomatic Swift pull generators: each
// stage is an IteratorProtocol object that pulls from its source (the same dataflow as the Lua coroutine / Python
// generator versions; Swift has no stackful coroutines, and async/await would measure the executor instead).
// Usage: app N   (prints N primes)
import Foundation

final class Counter: IteratorProtocol {
    var cur = 2
    func next() -> Int? { defer { cur += 1 }; return cur }
}

final class Filter: IteratorProtocol {
    var source: any IteratorProtocol<Int>
    let prime: Int
    init(_ s: any IteratorProtocol<Int>, _ p: Int) { source = s; prime = p }
    func next() -> Int? {
        while let i = source.next() {
            if i % prime != 0 { return i }
        }
        return nil
    }
}

let n = CommandLine.arguments.count > 1 ? Int(CommandLine.arguments[1]) ?? 1000 : 1000
var ch: any IteratorProtocol<Int> = Counter()
var out = ""
for _ in 0..<n {
    let prime = ch.next()!
    out += "\(prime)\n"
    ch = Filter(ch, prime)
}
print(out, terminator: "")

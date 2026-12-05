// AI-authored (agent-generated) Swift translation of the LRU benchmark (workload of PLB's bench/algorithm/lru;
// see lru/c/lru.c).  Idiomatic Swift: a Dictionary maps key -> slot index of a struct-of-arrays doubly linked
// list (indices instead of pointers) that keeps recency order.   Usage: app SIZE N  (prints hits, misses)
import Foundation

struct LRU {
    let size: Int
    var index: [UInt32: Int] = [:]
    var key: [UInt32], value: [UInt32], prev: [Int], next: [Int]
    var head = -1, tail = -1, free: [Int] = []

    init(size: Int) {
        self.size = size
        index.reserveCapacity(size * 2)
        key = [UInt32](repeating: 0, count: size)
        value = key
        prev = [Int](repeating: -1, count: size)
        next = prev
        free = Array((0..<size).reversed())
    }

    mutating func unlink(_ e: Int) {
        if prev[e] >= 0 { next[prev[e]] = next[e] } else { head = next[e] }
        if next[e] >= 0 { prev[next[e]] = prev[e] } else { tail = prev[e] }
    }

    mutating func pushBack(_ e: Int) {
        prev[e] = tail
        next[e] = -1
        if tail >= 0 { next[tail] = e } else { head = e }
        tail = e
    }

    mutating func touch(_ e: Int) {
        if tail != e { unlink(e); pushBack(e) }
    }

    mutating func get(_ k: UInt32) -> UInt32? {
        guard let e = index[k] else { return nil }
        touch(e)
        return value[e]
    }

    mutating func put(_ k: UInt32, _ v: UInt32) {
        if let e = index[k] { value[e] = v; touch(e); return }
        if index.count == size {
            let old = head
            unlink(old)
            index.removeValue(forKey: key[old])
            free.append(old)
        }
        let e = free.removeLast()
        key[e] = k
        value[e] = v
        index[k] = e
        pushBack(e)
    }
}

@inline(__always) func lcg(_ s: UInt64) -> UInt64 { (1103515245 &* s &+ 12345) & 0x7fffffff }

let args = CommandLine.arguments
let size = args.count > 1 ? Int(args[1]) ?? 100 : 100
let n = args.count > 2 ? Int(args[2]) ?? 1000 : 1000
let mod = UInt64(size * 10)
var s0: UInt64 = 0, s1: UInt64 = 1
var hit = 0, missed = 0
var lru = LRU(size: size)
for _ in 0..<n {
    s0 = lcg(s0)
    let n0 = UInt32(s0 % mod)
    lru.put(n0, n0)
    s1 = lcg(s1)
    let n1 = UInt32(s1 % mod)
    if lru.get(n1) != nil { hit += 1 } else { missed += 1 }
}
print(hit)
print(missed)

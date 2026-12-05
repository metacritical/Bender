// AI-authored (agent-generated) Swift translation of the merkletrees benchmark (workload of PLB's
// bench/algorithm/merkletrees; see merkletrees/c/merkletrees.c): nodes with optional hash/value, hash computed
// after creation, check validates.  Nodes are ARC-managed classes (freed when the last reference drops).
// Usage: app N
import Foundation

final class Node {
    var hasHash = false, hasValue = false
    var hash = 0, value = 0
    var left: Node?, right: Node?
}

func create(_ depth: Int) -> Node {
    let n = Node()
    if depth > 0 {
        n.left = create(depth - 1)
        n.right = create(depth - 1)
    } else {
        n.hasValue = true
        n.value = 1
    }
    return n
}

func getHash(_ n: Node) -> Int { n.hasHash ? n.hash : -1 }

func calHash(_ n: Node) {
    if n.hasHash { return }
    if n.hasValue {
        n.hash = n.value
        n.hasHash = true
    } else if let l = n.left, let r = n.right {
        calHash(l)
        calHash(r)
        n.hash = getHash(l) + getHash(r)
        n.hasHash = true
    }
}

func check(_ n: Node) -> Bool {
    if !n.hasHash { return false }
    if n.hasValue { return true }
    if let l = n.left, let r = n.right { return check(l) && check(r) }
    return false
}

let n = CommandLine.arguments.count > 1 ? Int(CommandLine.arguments[1]) ?? 10 : 10
let minDepth = 4
let maxDepth = max(minDepth + 2, n)
do {
    let depth = maxDepth + 1
    let t = create(depth)
    calHash(t)
    print("stretch tree of depth \(depth)\t root hash: \(getHash(t)) check: \(check(t))")
}
let longLived = create(maxDepth)
var d = minDepth
while d <= maxDepth {
    let iterations = 1 << (maxDepth - d + minDepth)
    var sum = 0
    for _ in 0..<iterations {
        let t = create(d)
        calHash(t)
        sum += getHash(t)
    }
    print("\(iterations)\t trees of depth \(d)\t root hash sum: \(sum)")
    d += 2
}
calHash(longLived)
print("long lived tree of depth \(maxDepth)\t root hash: \(getHash(longLived)) check: \(check(longLived))")

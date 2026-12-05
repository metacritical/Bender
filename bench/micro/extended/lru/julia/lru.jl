# AI-authored translation (agent-generated) of the LRU benchmark workload of
# Programming-Language-Benchmarks (bench/algorithm/lru/1.py, 1.go, ...):
# two LCG streams, put of one stream's key, get of the other's, count
# hits/misses.  Dict + intrusive doubly linked list.  Usage: julia lru.jl SIZE N

mutable struct Node
    key::Int
    value::Int
    prev::Union{Node,Nothing}
    next::Union{Node,Nothing}
end

mutable struct LRU
    size::Int
    map::Dict{Int,Node}
    head::Union{Node,Nothing}
    tail::Union{Node,Nothing}
end

function unlink!(l::LRU, n::Node)
    p = n.prev; nx = n.next
    if p === nothing; l.head = nx; else p.next = nx; end
    if nx === nothing; l.tail = p; else nx.prev = p; end
end

function push_back!(l::LRU, n::Node)
    n.prev = l.tail; n.next = nothing
    if l.tail === nothing; l.head = n; else l.tail.next = n; end
    l.tail = n
end

function touch!(l::LRU, n::Node)
    if l.tail !== n
        unlink!(l, n); push_back!(l, n)
    end
end

function get!(l::LRU, key::Int)
    n = get(l.map, key, nothing)
    n === nothing && return nothing
    touch!(l, n)
    return n.value
end

function put!(l::LRU, key::Int, value::Int)
    n = get(l.map, key, nothing)
    if n !== nothing
        n.value = value; touch!(l, n); return
    end
    if length(l.map) == l.size
        old = l.head
        unlink!(l, old)
        delete!(l.map, old.key)
    end
    n = Node(key, value, nothing, nothing)
    l.map[key] = n
    push_back!(l, n)
end

lcg(seed::Int) = (1103515245 * seed + 12345) % (1 << 31)

function main()
    size = length(ARGS) > 0 ? parse(Int, ARGS[1]) : 100
    n = length(ARGS) > 1 ? parse(Int, ARGS[2]) : 1000
    mod = size * 10
    l = LRU(size, Dict{Int,Node}(), nothing, nothing)
    s0 = 0; s1 = 1; hit = 0; missed = 0
    for _ in 1:n
        s0 = lcg(s0); n0 = s0 % mod
        put!(l, n0, n0)
        s1 = lcg(s1); n1 = s1 % mod
        if get!(l, n1) === nothing; missed += 1; else hit += 1; end
    end
    println(hit)
    println(missed)
end

main()

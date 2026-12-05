# AI-authored translation (agent-generated) of the Programming-Language-
# Benchmarks merkletrees program (bench/algorithm/merkletrees/1.rs).
# Usage: julia merkletrees.jl N

mutable struct Node
    hash::Union{Int,Nothing}
    value::Union{Int,Nothing}
    left::Union{Node,Nothing}
    right::Union{Node,Nothing}
end

make(d::Int) = d > 0 ? Node(nothing, nothing, make(d - 1), make(d - 1)) : Node(nothing, 1, nothing, nothing)

gethash(n::Node) = n.hash === nothing ? -1 : n.hash

function cal_hash!(n::Node)
    n.hash === nothing || return
    if n.value !== nothing
        n.hash = n.value
    elseif n.left !== nothing && n.right !== nothing
        cal_hash!(n.left); cal_hash!(n.right)
        n.hash = gethash(n.left) + gethash(n.right)
    end
end

function check(n::Node)::Bool
    n.hash === nothing && return false
    n.value !== nothing && return true
    (n.left !== nothing && n.right !== nothing) && return check(n.left) && check(n.right)
    return false
end

function main()
    n = length(ARGS) > 0 ? parse(Int, ARGS[1]) : 10
    min_depth = 4
    max_depth = max(min_depth + 2, n)
    stretch = max_depth + 1
    t = make(stretch); cal_hash!(t)
    println("stretch tree of depth $stretch\t root hash: $(gethash(t)) check: $(check(t))")
    long_lived = make(max_depth)
    d = min_depth
    while d <= max_depth
        iters = 1 << (max_depth - d + min_depth)
        s = 0
        for _ in 1:iters
            t = make(d); cal_hash!(t); s += gethash(t)
        end
        println("$iters\t trees of depth $d\t root hash sum: $s")
        d += 2
    end
    cal_hash!(long_lived)
    println("long lived tree of depth $max_depth\t root hash: $(gethash(long_lived)) check: $(check(long_lived))")
end

main()

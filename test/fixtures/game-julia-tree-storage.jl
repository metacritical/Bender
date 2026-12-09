# AI-authored allocation and identity witness; no elapsed measurements.
length(ARGS) == 2 || error("usage: game-julia-tree-storage.jl ABSOLUTE_SOURCE immutable|mutable")
isabspath(ARGS[1]) || error("expected an absolute Julia tree source path")
ARGS[2] in ("immutable", "mutable") || error("expected immutable or mutable")
include(ARGS[1])

const MUTABLE_CASE = ARGS[2] == "mutable"
const RETAINED = Ref{Any}(nothing)

Base.@noinline function hold_tree(depth::Int)
    RETAINED[] = bottom_up_tree(depth)
    return nothing
end

Base.@noinline function hold_empty(::Int)
    RETAINED[] = nothing
    return nothing
end

Base.@noinline function hold_leaves(repeats::Int)
    for _ in 1:repeats
        RETAINED[] = bottom_up_tree(0)
    end
    return nothing
end

function allocation_sample(f::F, arg::Int) where {F}
    # The counter window contains only one direct call. Only the leaf control
    # deliberately repeats work inside its called wrapper.
    before = Base.gc_num()
    f(arg)
    after = Base.gc_num()
    diff = Base.GC_Diff(after, before)
    return (diff.allocd, Base.gc_alloc_count(diff), diff.poolalloc, diff.bigalloc)
end

node_count(depth::Int) = (1 << (depth + 1)) - 1

function check_distinct(node::Node, seen::IdDict{Node,Nothing}, depth::Int)
    haskey(seen, node) && error("the mutable tree reused a node")
    seen[node] = nothing
    left, right = node.left, node.right
    if depth == 0
        left === nothing && right === nothing || error("expected a leaf")
        return 1
    end
    left !== nothing && right !== nothing || error("expected two children")
    return 1 + check_distinct(left, seen, depth - 1) + check_distinct(right, seen, depth - 1)
end

function report_counts(tag, counts, keys...)
    print(tag)
    for key in keys
        print(' ', key)
    end
    for count in counts
        print(' ', count)
    end
    println()
end

function main()
    Threads.nthreads() == 1 || error("require one Julia thread")
    ismutabletype(Node) == MUTABLE_CASE || error("Node mutability does not match the requested variant")

    # Warm the exact wrappers and sampler specializations before recording any
    # allocation deltas. Validate the tree consumer outside the counter window.
    for _ in 1:3
        allocation_sample(hold_tree, 2)
        item_check(RETAINED[])
        allocation_sample(hold_empty, 0)
        allocation_sample(hold_leaves, 4096)
        item_check(RETAINED[])
    end
    RETAINED[] = nothing

    if MUTABLE_CASE
        for depth in (0, 1, 4, 8)
            hold_tree(depth)
            seen = IdDict{Node,Nothing}()
            count = check_distinct(RETAINED[], seen, depth)
            count == length(seen) == node_count(depth) || error("wrong mutable identity count")
            println("identity ", depth, ' ', count)
        end
    end
    RETAINED[] = nothing
    GC.gc()

    for depth in (0, 1, 2, 4, 8, 10), rep in 1:2
        RETAINED[] = nothing
        counts = allocation_sample(hold_tree, depth)
        item_check(RETAINED[]) == node_count(depth) || error("wrong retained-tree checksum")
        report_counts("sample", counts, depth, rep)
    end

    RETAINED[] = nothing
    counts = allocation_sample(hold_empty, 0)
    RETAINED[] === nothing || error("empty control retained a value")
    report_counts("empty", counts)

    for rep in 1:2
        RETAINED[] = nothing
        counts = allocation_sample(hold_leaves, 4096)
        item_check(RETAINED[]) == 1 || error("wrong retained-leaf checksum")
        report_counts("leaf-repeat", counts, rep)
    end
    RETAINED[] = nothing
    println("runtime ", VERSION, ' ', Threads.nthreads())
end

main()

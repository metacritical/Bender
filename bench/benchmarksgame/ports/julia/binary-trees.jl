# AI-authored port of the Bender Benchmarks Game binary-trees algorithm.
struct Node
    left::Union{Node,Nothing}
    right::Union{Node,Nothing}
end
bottom_up_tree(d) = d == 0 ? Node(nothing,nothing) : Node(bottom_up_tree(d-1),bottom_up_tree(d-1))
item_check(t) = t.left === nothing ? 1 : 1 + item_check(t.left) + item_check(t.right)
function game_main(n::Int)
    maxdepth = max(4,n); stretchdepth = maxdepth+1
    println("stretch tree of depth $stretchdepth\t check: ", item_check(bottom_up_tree(stretchdepth)))
    longlived = bottom_up_tree(maxdepth)
    for d in 4:2:maxdepth
        iterations = 1 << (maxdepth-d+4); check = 0
        for _ in 1:iterations
            check += item_check(bottom_up_tree(d))
        end
        println("$iterations\t trees of depth $d\t check: $check")
    end
    println("long lived tree of depth $maxdepth\t check: ",item_check(longlived))
end
if abspath(PROGRAM_FILE) == @__FILE__
    game_main(isempty(ARGS) ? 10 : parse(Int, ARGS[1]))
end

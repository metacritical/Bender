# AI-authored oracle using the upstream definitions, not Julia's general sort.
src = read(ARGS[1], String)
for (start, stop) in (("function mandel(z)", "@test sum"), ("function qsort!", "@test issorted"))
    a = first(findfirst(start, src))
    b = first(findnext(stop, src, a))
    include_string(Main, src[a:prevind(src, b)], ARGS[1])
end
readwords(name) = ltoh.(reinterpret(UInt64, read(joinpath(ARGS[2], name))))
matrix = mandelperf()
@assert size(matrix) == (21,26)
counts = reinterpret(Float64, readwords("mandel"))
@assert length(counts) == 546
@assert all(counts[(i-1)*26+j] == matrix[i,j] for i in 1:21, j in 1:26)
@assert sum(counts) == 14791
for kind in ("uniform","duplicates")
    a = collect(reinterpret(Float64, readwords(kind * ".input")))
    @assert length(a) == 5000
    expected = sort(a)
    qsort!(a, 1, length(a))
    @assert issorted(a) && expected == a
    @assert reinterpret(UInt64, a) == readwords(kind * ".sorted")
end

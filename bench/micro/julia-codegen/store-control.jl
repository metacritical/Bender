# AI-authored diagnostic: preserve the vendored 500 outer-pass stores.
# Both variants run the same five million ordered terms. A volatile store
# makes store motion observable to LLVM, without a function call per term.
using InteractiveUtils, Printf
src = read(normpath(joinpath(@__DIR__,"../upstream/julia/perf.jl")), String)
start = first(findfirst("const _pisum_vol", src))
stop = first(findnext("@test abs(pisum()", src, start))
original = src[start:prevind(src, stop)]
include_string(Main, original)
@inline function store_pass!(p::Ptr{Float64}, x::Float64)
    Base.llvmcall("""
        %dst = inttoptr i64 %0 to ptr
        store volatile double %1, ptr %dst, align 8
        ret void
    """, Cvoid, Tuple{Ptr{Float64},Float64}, p, x)
end
Sys.WORD_SIZE == 64 || error("this probe uses the 64-bit Julia pointer ABI")
modified = replace(original, "const _pisum_vol = Ref(0.0)" => "",
                   "function pisum()" => "function pisum_each_store()",
                   "_pisum_vol[] = s" =>
                   "GC.@preserve _pisum_vol store_pass!(Base.unsafe_convert(Ptr{Float64}, _pisum_vol), s)")
include_string(Main, modified)
function measure(f::F) where F
    ans = Base.@noinline f()
    @assert ans === 1.6448340718480652
    start = time_ns()
    ans = Base.@noinline f()
    elapsed = (time_ns() - start) / 1e6
    @assert ans === 1.6448340718480652
    elapsed
end
outdir = only(ARGS)
mkdir(outdir)
for (name,f) in (("vendored",pisum), ("each_store",pisum_each_store))
    open(joinpath(outdir,name*".asm"), "w") do io
        code_native(io,f,Tuple{}; debuginfo=:none)
    end
    open(joinpath(outdir,name*".ll"), "w") do io
        code_llvm(io,f,Tuple{}; debuginfo=:none)
    end
end
open(joinpath(outdir,"paired.tsv"),"w") do io
    println(io,"block\tarm\tresult\twarm_ms")
    for i in 1:16
        order = isodd(i) ? (("vendored",pisum),("each_store",pisum_each_store)) :
                            (("each_store",pisum_each_store),("vendored",pisum))
        for (arm,f) in order
            @printf(io,"%d\t%s\t%.17g\t%.9f\n", i,arm,1.6448340718480652,measure(f))
        end
    end
end

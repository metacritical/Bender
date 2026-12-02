# AI-authored reflection/allocation probe. Run with --startup-file=no -t1.
# The workload definitions below come from the vendored file; do not run
# its timing driver or alter arithmetic to make a prettier native listing.
using InteractiveUtils, SHA, LinearAlgebra, Random, Statistics, Printf
length(ARGS) == 1 || error("usage: inspect.jl NEW_OUTPUT_DIRECTORY")
outdir = abspath(only(ARGS))
mkdir(outdir)
src = normpath(joinpath(@__DIR__, "../upstream/julia/perf.jl"))
text = read(src, String)
function fragment(begintext, endtext)
    a = first(findfirst(begintext, text))
    b = first(findnext(endtext, text, a))
    text[a:prevind(text, b)]
end
for (a,b) in (("fib(n) =", "@test fib"), ("function parseintperf", "@timeit parseintperf"),
              ("function mandel(z)", "@test sum"), ("function qsort!", "@test issorted"),
              ("const _pisum_vol", "@test abs"), ("function randmatstat", "(s1, s2) ="),
              ("    function printfd", "    printfd(1)"))
    include_string(Main, fragment(a,b), src)
end
# The upstream matrix multiply is an expression; name it for reflection.
expr = only(match(r"^@timeit (.+) \"matrix_multiply\"$"m, text).captures)
include_string(Main, "probe_matmul() = " * expr, src)
BLAS.set_num_threads(1)
Random.seed!(1776)

# Store into an already allocated, concretely typed sink. This keeps results
# observable without charging a boxed inspection result or caller setup.
Base.@noinline function measured(f::F, args::A, sink::Ref{T}) where {F,A,T}
    @allocated (sink[] = f(args...))
end

function inspect(io, label, f::F, prep, check) where F
    args = prep()
    sig = typeof(args)
    result = f(args...)
    check(result) || error("bad warm result: $label")
    sink = Ref{typeof(result)}(result)
    measured(f, prep(), sink) # exclude compilation of the measurement wrapper
    bytes = Int[]
    for _ in 1:3
        push!(bytes, measured(f, prep(), sink))
        check(sink[]) || error("bad observed result: $label")
    end
    ci, rt = only(code_typed(f, sig; optimize=true))
    open(joinpath(outdir, label * ".typed"), "w") do out
        show(out, MIME"text/plain"(), ci)
        println(out, "\nreturn type: ", rt)
    end
    open(joinpath(outdir, label * ".ll"), "w") do out
        code_llvm(out, f, sig; optimize=true, debuginfo=:none)
    end
    open(joinpath(outdir, label * ".asm"), "w") do out
        code_native(out, f, sig; debuginfo=:none)
    end
    println(io, join((label, string(sig), string(rt), join(bytes, ",")), "\t"))
end

open(joinpath(outdir, "meta.txt"), "w") do io
    println(io, "Julia ", VERSION, "; ", Sys.MACHINE, "; CPU ", Sys.CPU_NAME)
    println(io, "Julia threads: ", Threads.nthreads(), "; BLAS threads: ", BLAS.get_num_threads())
    println(io, "BLAS: ", BLAS.get_config())
    println(io, "vendored perf.jl sha256: ", bytes2hex(sha256(codeunits(text))))
end
open(joinpath(outdir, "allocations.tsv"), "w") do io
    println(io, "function\targument_types\tinferred_return\twarm_bytes_3_calls")
    inspect(io, "recursion_fibonacci", fib, ()->(20,), x->x==6765)
    inspect(io, "parse_integers", parseintperf, ()->(1000,), x->x isa UInt32)
    inspect(io, "userfunc_mandelbrot", mandelperf, ()->(), x->sum(x)==14791)
    inspect(io, "mandel_inner", mandel, ()->(ComplexF64(-0.75,0.1),), x->0<=x<=80)
    inspect(io, "recursion_quicksort", sortperf, ()->(5000,), x->length(x)==5000 && issorted(x))
    inspect(io, "qsort_inner", qsort!, ()->(rand(5000),1,5000), issorted)
    inspect(io, "iteration_pi_sum", pisum, ()->(), x->x===1.6448340718480652)
    inspect(io, "matrix_statistics", randmatstat, ()->(1000,), x->all(y->0.5<y<1.0, x))
    inspect(io, "matrix_multiply", probe_matmul, ()->(), x->size(x)==(1000,1000) && isfinite(x[1]))
    inspect(io, "print_to_file", printfd, ()->(100000,), isnothing)
end

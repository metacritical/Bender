# AI-authored diagnostic. Ordinary Julia uses its configured BLAS; the separate
# control deliberately uses the same LP64 CBLAS entry and buffers as Bender.
using LinearAlgebra, Random
BLAS.set_num_threads(1)
Random.seed!(1776)
const lib = ENV["BENDER_BLAS_LIB"]
const n = 1000
function ordinary()
    start = time_ns()
    a, b = rand(n,n), rand(n,n)
    ready = time_ns()
    c = a*b
    done = time_ns()
    @assert all(isfinite,c)
    println("ordinary ", (done-start)/1e6, " ", (done-ready)/1e6)
end
function shared(a,b,c)
    start = time_ns()
    ccall((:cblas_dgemm,lib), Cvoid,
          (Cint,Cint,Cint,Cint,Cint,Cint,Cdouble,Ptr{Cdouble},Cint,Ptr{Cdouble},Cint,Cdouble,Ptr{Cdouble},Cint),
          102,111,111,n,n,n,1.,a,n,b,n,0.,c,n)
    println("shared ", (time_ns()-start)/1e6)
end
for _ in 1:6
    ordinary()
end
dir=ENV["MATRIX_DATA"]
readmatrix(file) = reshape(reinterpret(Float64,read(joinpath(dir,file))),n,n)
a,b,c = readmatrix("a"),readmatrix("b"),zeros(n,n)
for _ in 1:6
    shared(a,b,c)
end
write(joinpath(dir,"julia-output"),c)

# AI-authored Float32 companion benchmark; does not change the stock suite.
using LinearAlgebra
using Printf
using Statistics

function read_operand(io, n)
    words = read!(io, Matrix{UInt32}(undef, n, n))
    # A row-major stream fills the columns of the transpose in Julia.
    return permutedims(reinterpret(Float32, ltoh.(words)))
end

function check_result(result, reference)
    worst = 0.0
    for i in eachindex(result, reference)
        want = reference[i]
        scaled = abs(Float64(result[i]) - want) / max(1.0, abs(want))
        scaled <= 0.0002 || error("output cell $i: got $(result[i]), want $want")
        worst = max(worst, scaled)
    end
    return worst
end

function main(args)
    length(args) in (3, 4) || error("usage: julia julia.jl n reps input.f32le [threads]")
    n, reps = parse(Int, args[1]), parse(Int, args[2])
    threads = length(args) == 4 ? parse(Int, args[4]) : 1
    n > 0 && 0 < reps < typemax(Int) || error("n and reps must be positive")
    threads > 0 || error("CPU worker count must be positive")
    input_bytes = Base.Checked.checked_mul(8, Base.Checked.checked_mul(n, n))
    a, b = open(args[3], "r") do io
        filesize(io) == input_bytes || error("expected exactly $input_bytes input bytes")
        return read_operand(io, n), read_operand(io, n)
    end

    BLAS.set_num_threads(threads)
    reference = Float64.(a) * Float64.(b)
    samples = Vector{Float64}(undef, reps)
    first_ms = 0.0
    worst = 0.0
    for i in 0:reps
        GC.gc()
        start = time_ns()
        result = a * b
        ms = (time_ns() - start) / 1e6
        ms > 0 || error("timer resolution insufficient")
        if i == 0
            first_ms = ms
        else
            samples[i] = ms
        end
        worst = max(worst, check_result(result, reference))
    end

    println("backend,boundary,n,reps,first_ms,median_ms,min_ms,max_ms,max_scaled_error")
    @printf("julia,prebuilt-f32,%d,%d,%.6f,%.6f,%.6f,%.6f,%.8g\n",
            n, reps, first_ms, median(samples), minimum(samples), maximum(samples), worst)
end

main(ARGS)

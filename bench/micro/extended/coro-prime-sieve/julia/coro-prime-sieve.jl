# AI-authored translation (agent-generated) of the coro-prime-sieve benchmark
# (Programming-Language-Benchmarks bench/algorithm/coro-prime-sieve/1.go /
# 1.py): chain of coroutines (Julia Tasks) connected by unbuffered Channels,
# one filter per prime found; prints the first N primes, one per line.
# Usage: julia coro-prime-sieve.jl N

function generate(ch::Channel{Int})
    i = 2
    while true
        put!(ch, i)
        i += 1
    end
end

function filter_multiples(src::Channel{Int}, dst::Channel{Int}, prime::Int)
    while true
        i = take!(src)
        i % prime != 0 && put!(dst, i)
    end
end

function main()
    n = length(ARGS) > 0 ? parse(Int, ARGS[1]) : 100
    ch = Channel{Int}(0)
    @async generate(ch)
    out = IOBuffer()
    for _ in 1:n
        prime = take!(ch)
        println(out, prime)
        src = ch                 # fresh bindings per iteration: @async captures variables
        dst = Channel{Int}(0)
        @async filter_multiples(src, dst, prime)
        ch = dst
    end
    print(String(take!(out)))
end

main()

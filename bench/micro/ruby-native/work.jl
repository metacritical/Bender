# AI-authored Julia port of the Ruby compiler blog worker workloads.
function oddprime(n)
    divisor = 3
    while divisor * divisor <= n
        n % divisor == 0 && return false
        divisor += 2
    end
    return true
end

Base.@noinline function fib(n)
    n < 2 ? n : fib(n - 1) + fib(n - 2)
end

function work(kind, workers, n)
    @assert kind in ("primes", "fib") && workers > 0 && 24 % workers == 0
    tasks = map(0:workers-1) do id
        Threads.@spawn begin
            total = 0
            if kind == "primes"
                for candidate in 3+2*id:2*workers:1_999_999
                    total += oddprime(candidate)
                end
            else
                for _ in 1:div(24, workers)
                    total += fib(n)
                end
            end
            total
        end
    end
    sum(fetch, tasks) + (kind == "primes")
end

println(work(ARGS[1], parse(Int, ARGS[2]), Base.inferencebarrier(30)))

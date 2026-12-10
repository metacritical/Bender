# AI-authored clock-only diagnostic; no benchmark work is measured.
function main()
    @assert Threads.nthreads() == 1 "clock probe requires one Julia thread"
    previous = time_ns()
    minimum = typemax(UInt64)
    positive = 0
    for _ in 1:2048
        now = time_ns()
        @assert now >= previous "Julia clock moved backward"
        ticks = now - previous
        previous = now
        if ticks != 0
            minimum = min(minimum, ticks)
            positive += 1
        end
    end
    @assert positive > 0 "Julia clock produced no positive deltas"
    println("hex-clock-v1 julia 2048 1000000000 ", minimum, " ", positive)
end

main()

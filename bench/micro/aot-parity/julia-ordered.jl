# AI-authored diagnostic. Same prepacked inputs, increasing-k binary64
# arithmetic, complete Gram/square/fourth products, and both trace vectors.
using SHA

function gram!(g, a, m, n)
    @inbounds for i in 0:n-1, j in 1:n
        s = 0.0
        for k in 0:m-1
            s += a[k*n+i+1] * a[k*n+j]
        end
        g[i*n+j] = s
    end
end

function product!(c, a, b, n)
    fill!(c, 0.0)
    @inbounds for i in 0:n-1, k in 0:n-1
        a_ik = a[i*n+k+1]
        # These iterations touch independent outputs. Every output still
        # performs its own accumulation in increasing k order.
        @simd for j in 1:n
            c[i*n+j] += a_ik * b[k*n+j]
        end
    end
end

function trace4!(g, square, fourth, a, m, n, capture)
    gram!(g, a, m, n)
    product!(square, g, g, n)
    product!(fourth, square, square, n)
    if capture !== nothing
        for matrix in (g, square, fourth), value in matrix
            write(capture, htol(reinterpret(UInt64,value)))
        end
    end
    acc = 0.0
    @inbounds for i in 1:n
        acc += fourth[(i-1)*n+i]
    end
    acc
end

function ordered_mean(a)
    s = 0.0
    for x in a
        s += x
    end
    s / length(a)
end

function relstd(a)
    mu = ordered_mean(a)
    s = 0.0
    for x in a
        d = x - mu
        s += d * d
    end
    sqrt(s / (length(a)-1)) / mu
end

function replay(inputs, capture=nothing)
    g1, p1, p2 = (Vector{Float64}(undef,400) for _ in 1:3)
    g2, q1, q2 = (Vector{Float64}(undef,100) for _ in 1:3)
    v, w = Vector{Float64}(undef,1000), Vector{Float64}(undef,1000)
    for trial in 1:1000
        offset = (trial-1)*200
        @views v[trial] = trace4!(g1, p1, p2, inputs[offset+1:offset+100], 5, 20, capture)
        @views w[trial] = trace4!(g2, q1, q2, inputs[offset+101:offset+200], 10, 10, capture)
    end
    relstd(v), relstd(w), v, w
end

function checked(result, expected)
    first, second, v, w = result
    isfinite(second) || error("unexpected second statistic")
    vals = [first; v; w]
    reinterpret(UInt64, vals) == expected || error("ordered inputs did not reproduce Bender's trace bits")
end

function main()
    length(ARGS) == 5 || error("usage: julia-ordered.jl packed-inputs exact-traces exact-products count exact|sample")
    input = ltoh.(reinterpret(UInt64, read(ARGS[1])))
    expected = ltoh.(reinterpret(UInt64, read(ARGS[2])))
    length(input) == 200_000 && length(expected) == 2001 || error("invalid proof files")
    inputs = reinterpret(Float64,input)
    expected_products = read(ARGS[3])
    length(expected_products) == 12_000_000 || error("invalid complete product fixture")
    products = IOBuffer()
    checked(replay(inputs,products),expected)
    take!(products) == expected_products || error("ordered products did not match all Bender cells")
    checked(replay(inputs),expected) # compile the uninstrumented specialization before timing
    count = parse(Int,ARGS[4])
    count > 0 || error("nonpositive sample count")
    ARGS[5] in ("exact","sample") || error("unknown mode")
    checked(replay(inputs),expected)
    for _ in 1:count
        if ARGS[5] == "sample"
            start = time_ns()
            result = replay(inputs)
            elapsed = time_ns() - start
            checked(result,expected)
            println("sample_ns,",elapsed)
        else
            checked(replay(inputs),expected)
        end
    end
    println("trace_sha256,",bytes2hex(sha256(read(ARGS[2]))))
    println("products_sha256,",bytes2hex(sha256(expected_products)))
end

main()

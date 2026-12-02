# AI-authored oracle using the two dense products in vendored Julia randmatstat.
using LinearAlgebra, Statistics
using Printf: @printf
BLAS.set_num_threads(1)
function compare(path)
    open(path) do io
        doubles(n) = reinterpret(Float64, ltoh.(read!(io, Vector{UInt64}(undef,n))))
        # The Bender port indexes m[i*n+j]. Julia reshape alone would transpose it.
        matrix() = permutedims(reshape(doubles(25),5,5))
        v, w = zeros(1000), zeros(1000)
        for i in eachindex(v)
            a,b,c,d = matrix(),matrix(),matrix(),matrix()
            P, Q = [a b c d], [a b; c d]
            v[i], w[i] = tr((P'P)^4), tr((Q'Q)^4)
        end
        bv, bw, stats = doubles(1000), doubles(1000), doubles(2)
        eof(io) || error("trailing data")
        # No cancellation near zero for these trace-of-even-power samples.
        rel(x,y) = maximum(abs.((x .- y) ./ y))
        metrics = [std(v)/mean(v), std(w)/mean(w)]
        errs = (rel(v,bv), rel(w,bw), rel(metrics,stats))
        all(x->x <= 1e-12, errs) || error("relative error: $errs")
        @printf("1000 shared trials; Bender statistics %.17g %.17g; Julia %.17g %.17g; maximum relative errors v %.3g w %.3g statistics %.3g\n",
                stats..., metrics..., errs...)
    end
end
compare(only(ARGS))

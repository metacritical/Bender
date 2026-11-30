# AI-authored port of the Bender Benchmarks Game spectralnorm algorithm.
using Printf
function atav!(n, v, w, tmp)
    for i in 0:n-1
        s = 0.0
        for j in 0:n-1
            t = i+j
            s += (1.0 / (t*(t+1)/2+i+1))*v[j+1]
        end
        tmp[i+1] = s
    end
    for i in 0:n-1
        s = 0.0
        for j in 0:n-1
            t = i+j
            s += (1.0 / (t*(t+1)/2+j+1))*tmp[j+1]
        end
        w[i+1] = s
    end
end
function game_main(n::Int)
    u = ones(n); v = zeros(n); tmp = zeros(n)
    for _ in 1:10
        atav!(n,u,v,tmp); atav!(n,v,u,tmp)
    end
    uv = 0.0; vv = 0.0
    for i in 1:n
        uv += u[i]*v[i]; vv += v[i]*v[i]
    end
    @printf("%.9f\n", sqrt(uv/vv))
end
if abspath(PROGRAM_FILE) == @__FILE__
    game_main(isempty(ARGS) ? 100 : parse(Int, ARGS[1]))
end

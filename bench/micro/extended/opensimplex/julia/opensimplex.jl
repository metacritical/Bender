# AI-authored (agent-generated) Julia translation of opensimplex/c/opensimplex.c, itself an
# AI-authored implementation of Kurt Spencer's public-domain OpenSimplex noise algorithm
# (https://gist.github.com/KdotJPG/b1270127455a94ac5d19).  Written fresh from that C file; no
# third-party source is copied.   Usage: julia opensimplex.jl PASSES
using Printf

const STRETCH = -0.211324865405187
const SQUISH = 0.366025403784439
const NORM = 47.0
const GRAD = (5, 2, 2, 5, -5, 2, -2, 5, 5, -2, 2, -5, -5, -2, -2, -5)   # 1-based access

function seed_perm(seed::Int)
    src = collect(0:255)
    perm = zeros(Int, 256)                    # perm[i+1] = C perm[i]
    s = reinterpret(UInt64, Int64(seed))
    for _ in 1:3
        s = s * 0x5851f42d4c957f2d + 0x14057b7ef767814f   # UInt64 arithmetic wraps
    end
    for i in 255:-1:0
        s = s * 0x5851f42d4c957f2d + 0x14057b7ef767814f
        r = rem(reinterpret(Int64, s) + 31, i + 1)        # truncated remainder, like C
        r < 0 && (r += i + 1)
        perm[i+1] = src[r+1]
        src[r+1] = src[i+1]
    end
    return perm
end

@inline function contrib(perm::Vector{Int}, xi::Int, yi::Int, dx::Float64, dy::Float64)
    a = 2.0 - dx * dx - dy * dy
    a <= 0 && return 0.0
    g = perm[((perm[(xi & 255) + 1] + yi) & 255) + 1] & 14
    a *= a
    return a * a * (GRAD[g+1] * dx + GRAD[g+2] * dy)
end

function noise2(perm::Vector{Int}, x::Float64, y::Float64)
    so = (x + y) * STRETCH
    xs = x + so; ys = y + so
    xb = floor(Int, xs); yb = floor(Int, ys)
    sq = (xb + yb) * SQUISH
    dx0 = x - (xb + sq); dy0 = y - (yb + sq)
    fx = xs - xb; fy = ys - yb; sum = fx + fy
    v = 0.0
    v += contrib(perm, xb + 1, yb, dx0 - 1 - SQUISH, dy0 - 0 - SQUISH)
    v += contrib(perm, xb, yb + 1, dx0 - 0 - SQUISH, dy0 - 1 - SQUISH)
    if sum <= 1
        z = 1 - sum
        if z > fx || z > fy
            if fx > fy
                ex = xb + 1; ey = yb - 1; edx = dx0 - 1; edy = dy0 + 1
            else
                ex = xb - 1; ey = yb + 1; edx = dx0 + 1; edy = dy0 - 1
            end
        else
            ex = xb + 1; ey = yb + 1
            edx = dx0 - 1 - 2 * SQUISH; edy = dy0 - 1 - 2 * SQUISH
        end
    else
        z = 2 - sum
        if z < fx || z < fy
            if fx > fy
                ex = xb + 2; ey = yb; edx = dx0 - 2 - 2 * SQUISH; edy = dy0 - 2 * SQUISH
            else
                ex = xb; ey = yb + 2; edx = dx0 - 2 * SQUISH; edy = dy0 - 2 - 2 * SQUISH
            end
        else
            ex = xb; ey = yb; edx = dx0; edy = dy0
        end
        xb += 1; yb += 1
        dx0 = dx0 - 1 - 2 * SQUISH
        dy0 = dy0 - 1 - 2 * SQUISH
    end
    v += contrib(perm, xb, yb, dx0, dy0)
    v += contrib(perm, ex, ey, edx, edy)
    return v / NORM
end

function main()
    passes = length(ARGS) > 0 ? parse(Int, ARGS[1]) : 1
    total = 0.0
    for p in 0:passes-1
        perm = seed_perm(p)
        for y in 0:1023
            for x in 0:1023
                total += noise2(perm, x / 64.0, y / 64.0)
            end
        end
    end
    @printf("%.6f\n", total)
end

main()

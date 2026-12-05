# AI-authored (agent-generated) Julia implementation of the OpenSimplex 2D noise benchmark
# (algorithm: OpenSimplex noise by Kurt Spencer, public domain
# https://gist.github.com/KdotJPG/b1270127455a94ac5d19).
# Usage: julia opensimplex.jl PASSES     -> prints sum, 6 decimals
using Printf

const STRETCH = -0.211324865405187
const SQUISH = 0.366025403784439
const NORM = 47.0
const GRAD = Int[5, 2, 2, 5, -5, 2, -2, 5, 5, -2, 2, -5, -5, -2, -2, -5]

function make_perm(seed::Int)
    c1 = reinterpret(Int64, 0x5851F42D4C957F2D)
    c2 = reinterpret(Int64, 0x14057B7EF767814F)
    perm = zeros(Int, 256)
    source = collect(0:255)
    s = Int64(seed)
    for _ in 1:3
        s = s * c1 + c2            # wrapping Int64 arithmetic
    end
    for i in 255:-1:0
        s = s * c1 + c2
        r = Int(rem(s + 31, Int64(i + 1)))   # truncated remainder, like C/Java
        r < 0 && (r += i + 1)
        perm[i+1] = source[r+1]
        source[r+1] = source[i+1]
    end
    return perm
end

@inline fast_floor(x::Float64) = (xi = unsafe_trunc(Int, x); x < xi ? xi - 1 : xi)

@inline function extrapolate(perm::Vector{Int}, xsb::Int, ysb::Int, dx::Float64, dy::Float64)
    index = perm[((perm[(xsb & 0xFF) + 1] + ysb) & 0xFF) + 1] & 0x0E
    return GRAD[index+1] * dx + GRAD[index+2] * dy
end

function noise_eval(perm::Vector{Int}, x::Float64, y::Float64)
    stretch_offset = (x + y) * STRETCH
    xs = x + stretch_offset
    ys = y + stretch_offset
    xsb = fast_floor(xs)
    ysb = fast_floor(ys)
    squish_offset = (xsb + ysb) * SQUISH
    xb = xsb + squish_offset
    yb = ysb + squish_offset
    xins = xs - xsb
    yins = ys - ysb
    in_sum = xins + yins
    dx0 = x - xb
    dy0 = y - yb
    value = 0.0
    dx1 = dx0 - 1 - SQUISH
    dy1 = dy0 - 0 - SQUISH
    attn1 = 2 - dx1 * dx1 - dy1 * dy1
    if attn1 > 0
        attn1 *= attn1
        value += attn1 * attn1 * extrapolate(perm, xsb + 1, ysb + 0, dx1, dy1)
    end
    dx2 = dx0 - 0 - SQUISH
    dy2 = dy0 - 1 - SQUISH
    attn2 = 2 - dx2 * dx2 - dy2 * dy2
    if attn2 > 0
        attn2 *= attn2
        value += attn2 * attn2 * extrapolate(perm, xsb + 0, ysb + 1, dx2, dy2)
    end
    local dx_ext::Float64, dy_ext::Float64, xsv_ext::Int, ysv_ext::Int
    if in_sum <= 1
        zins = 1 - in_sum
        if zins > xins || zins > yins
            if xins > yins
                xsv_ext = xsb + 1; ysv_ext = ysb - 1; dx_ext = dx0 - 1; dy_ext = dy0 + 1
            else
                xsv_ext = xsb - 1; ysv_ext = ysb + 1; dx_ext = dx0 + 1; dy_ext = dy0 - 1
            end
        else
            xsv_ext = xsb + 1; ysv_ext = ysb + 1
            dx_ext = dx0 - 1 - 2 * SQUISH
            dy_ext = dy0 - 1 - 2 * SQUISH
        end
    else
        zins = 2 - in_sum
        if zins < xins || zins < yins
            if xins > yins
                xsv_ext = xsb + 2; ysv_ext = ysb + 0
                dx_ext = dx0 - 2 - 2 * SQUISH
                dy_ext = dy0 + 0 - 2 * SQUISH
            else
                xsv_ext = xsb + 0; ysv_ext = ysb + 2
                dx_ext = dx0 + 0 - 2 * SQUISH
                dy_ext = dy0 - 2 - 2 * SQUISH
            end
        else
            dx_ext = dx0; dy_ext = dy0; xsv_ext = xsb; ysv_ext = ysb
        end
        xsb += 1
        ysb += 1
        dx0 = dx0 - 1 - 2 * SQUISH
        dy0 = dy0 - 1 - 2 * SQUISH
    end
    attn0 = 2 - dx0 * dx0 - dy0 * dy0
    if attn0 > 0
        attn0 *= attn0
        value += attn0 * attn0 * extrapolate(perm, xsb, ysb, dx0, dy0)
    end
    attn_ext = 2 - dx_ext * dx_ext - dy_ext * dy_ext
    if attn_ext > 0
        attn_ext *= attn_ext
        value += attn_ext * attn_ext * extrapolate(perm, xsv_ext, ysv_ext, dx_ext, dy_ext)
    end
    return value / NORM
end

function main()
    passes = length(ARGS) > 0 ? parse(Int, ARGS[1]) : 1
    result = 0.0
    for p in 0:passes-1
        perm = make_perm(p)
        for y in 0:1023
            sy = y / 64.0
            for x in 0:1023
                result += noise_eval(perm, x / 64.0, sy)
            end
        end
    end
    @printf("%.6f\n", result)
end

main()

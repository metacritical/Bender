# AI-authored (agent-generated) pure-Julia SHA-256 (FIPS 180-4) implementing the
# sha256 benchmark workload (workload defined by this suite): for ROUNDS rounds, for each line of data.txt append
# hex(sha256(line)) to allHash; then print hex(sha256(all lines concatenated))
# and hex(sha256(allHash)).  Not the SHA stdlib - an explicit implementation.
# Usage: julia sha256.jl ROUNDS     (reads data.txt from the cwd)

const K = UInt32[
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2]

@inline rotr(x::UInt32, n) = (x >> n) | (x << (32 - n))

function sha256_hex(msg::Vector{UInt8})
    n = length(msg)
    padlen = mod(55 - n, 64)
    buf = Vector{UInt8}(undef, n + 1 + padlen + 8)
    copyto!(buf, 1, msg, 1, n)
    buf[n+1] = 0x80
    buf[n+2:n+1+padlen] .= 0x00
    bits = UInt64(n) * 8
    for i in 0:7
        buf[end-i] = UInt8((bits >> (8 * i)) & 0xff)
    end
    h = UInt32[0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19]
    w = Vector{UInt32}(undef, 64)
    for off in 0:64:length(buf)-1
        for i in 0:15
            j = off + 4 * i
            w[i+1] = (UInt32(buf[j+1]) << 24) | (UInt32(buf[j+2]) << 16) | (UInt32(buf[j+3]) << 8) | UInt32(buf[j+4])
        end
        for i in 17:64
            x = w[i-15]; y = w[i-2]
            s0 = rotr(x, 7) ⊻ rotr(x, 18) ⊻ (x >> 3)
            s1 = rotr(y, 17) ⊻ rotr(y, 19) ⊻ (y >> 10)
            w[i] = w[i-16] + s0 + w[i-7] + s1
        end
        a, b, c, d, e, f, g, hh = h
        for i in 1:64
            S1 = rotr(e, 6) ⊻ rotr(e, 11) ⊻ rotr(e, 25)
            ch = (e & f) ⊻ (~e & g)
            t1 = hh + S1 + ch + K[i] + w[i]
            S0 = rotr(a, 2) ⊻ rotr(a, 13) ⊻ rotr(a, 22)
            maj = (a & b) ⊻ (a & c) ⊻ (b & c)
            t2 = S0 + maj
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2
        end
        h[1] += a; h[2] += b; h[3] += c; h[4] += d; h[5] += e; h[6] += f; h[7] += g; h[8] += hh
    end
    join(string(x, base=16, pad=8) for x in h)
end

function main()
    rounds = length(ARGS) > 0 ? parse(Int, ARGS[1]) : 2
    lines = [Vector{UInt8}(l) for l in split(read("data.txt", String), '\n') if !isempty(l)]
    all = IOBuffer()
    for _ in 1:rounds, line in lines
        write(all, sha256_hex(line))
    end
    println(sha256_hex(reduce(vcat, lines)))
    println(sha256_hex(take!(all)))
end

main()

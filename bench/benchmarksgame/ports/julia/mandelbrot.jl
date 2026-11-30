# AI-authored port of the Bender Benchmarks Game mandelbrot algorithm.
function game_main(n::Int)
    out = UInt8[]; append!(out, codeunits("P4\n$n $n\n"))
    for y in 0:n-1
        ci = 2.0*y/n-1.0; byte = 0; bits = 0
        for x in 0:n-1
            cr = 2.0*x/n-1.5; zi = 0.0; zr = 0.0; i = 0
            while i < 50
                zr2 = zr*zr; zi2 = zi*zi
                zi = 2.0*(zr*zi)+ci; zr = (zr2-zi2)+cr
                if zr*zr+zi*zi > 4.0
                    break
                end
                i += 1
            end
            byte = (byte << 1) & 255
            if i == 50
                byte |= 1
            end
            bits += 1
            if bits == 8
                push!(out,byte); byte = 0; bits = 0
            end
        end
        if bits > 0
            push!(out,(byte << (8-bits)) & 255)
        end
    end
    write(stdout,out)
end
if abspath(PROGRAM_FILE) == @__FILE__
    game_main(isempty(ARGS) ? 200 : parse(Int, ARGS[1]))
end

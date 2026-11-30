# AI-authored port of the Bender Benchmarks Game fannkuch algorithm.
function game_main(n::Int)
    perm = collect(0:n-1); count = zeros(Int,n); q = similar(perm)
    maxflips = 0; checksum = 0; sign = 1; r = n; running = true
    while running
        while r != 1
            count[r] = r; r -= 1
        end
        copyto!(q, perm); flips = 0; k = q[1]
        while k != 0
            i = 1; j = k+1
            while i < j
                q[i],q[j] = q[j],q[i]; i += 1; j -= 1
            end
            flips += 1; k = q[1]
        end
        maxflips = max(maxflips,flips); checksum += sign*flips
        generated = false
        while !generated && running
            if r == n
                generated = true; running = false
            else
                p0 = perm[1]
                for i in 1:r
                    perm[i] = perm[i+1]
                end
                perm[r+1] = p0; count[r+1] -= 1
                if count[r+1] > 0
                    generated = true
                else
                    r += 1
                end
            end
        end
        sign = -sign
    end
    println(checksum); println("Pfannkuchen($n) = $maxflips")
end
if abspath(PROGRAM_FILE) == @__FILE__
    game_main(isempty(ARGS) ? 7 : parse(Int, ARGS[1]))
end

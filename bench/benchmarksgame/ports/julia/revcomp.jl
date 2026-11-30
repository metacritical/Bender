# AI-authored port of the Bender Benchmarks Game revcomp algorithm.
function game_main()
    data = read(stdin,String); table = Dict{UInt8,UInt8}()
    for (a,b) in zip(codeunits("ACGTUMRWSYKVHDBN"),codeunits("TGCAAKYWSRMBDHVN"))
        table[a]=b; table[a+0x20]=b
    end
    out=IOBuffer(); bases=UInt8[]; active=false
    function emit()
        col=0
        for b in Iterators.reverse(bases)
            write(out,get(table,b,b)); col+=1
            if col==60
                write(out,UInt8('\n')); col=0
            end
        end
        if col != 0
            write(out,UInt8('\n'))
        end
        empty!(bases)
    end
    for line in split(data,'\n')
        if startswith(line,">")
            if active; emit(); end
            active=true; write(out,line,'\n')
        else
            append!(bases,codeunits(line))
        end
    end
    if active; emit(); end
    write(stdout,take!(out))
end
if abspath(PROGRAM_FILE) == @__FILE__; game_main(); end

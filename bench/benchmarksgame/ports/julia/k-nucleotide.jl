# AI-authored port of the Bender Benchmarks Game k-nucleotide algorithm.
using Printf
function countk(bases,k)
    table=Dict{String,Int}()
    for i in 1:length(bases)-k+1
        key=bases[i:i+k-1]; table[key]=get(table,key,0)+1
    end
    table
end
function game_main()
    raw=read(stdin,String); buffer=IOBuffer(); active=false
    for line in split(raw,'\n')
        if startswith(line,">")
            active=startswith(line,">THREE")
        elseif active
            write(buffer,line)
        end
    end
    bases=uppercase(String(take!(buffer)))
    for k in (1,2)
        table=countk(bases,k); total=sum(values(table))
        for (key,value) in sort!(collect(table),by=p->(-p.second,p.first))
            @printf("%s %.3f\n",key,100*(value/total))
        end
        println()
    end
    for p in ("GGT","GGTA","GGTATT","GGTATTTTAATT","GGTATTTTAATTTATAGT")
        println(get(countk(bases,length(p)),p,0),'\t',p)
    end
end
if abspath(PROGRAM_FILE) == @__FILE__; game_main(); end

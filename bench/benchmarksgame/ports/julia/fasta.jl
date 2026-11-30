# AI-authored port of the Bender Benchmarks Game fasta algorithm.
const ALU="GGCCGGGCGCGGTGGCTCACGCCTGTAATCCCAGCACTTTGGGAGGCCGAGGCGGGCGGATCACCTGAGGTCAGGAGTTCGAGACCAGCCTGGCCAACATGGTGAAACCCCGTCTCTACTAAAAATACAAAAATTAGCCGGGCGTGGTGGCGCGCGCCTGTAATCCCAGCTACTCGGGAGGCTGAGGCAGGAGAATCGCTTGAACCCGGGAGGCGGAGGTTGCAGTGAGCCGAGATCGCGCCACTGCACTCCAGCCTGGGCGACAGAGCGAGACTCCGTCTCAAAAA"
function game_main(n::Int)
    out=IOBuffer(); alu=codeunits(ALU); pos=1; seed=42
    write(out,">ONE Homo sapiens alu\n")
    for i in 1:2*n
        write(out,alu[pos]); pos=pos%length(alu)+1
        if i%60==0 || i==2*n; write(out,UInt8('\n')); end
    end
    function randomseq(chars,probs,count)
        cumulative=cumsum(probs); bytes=codeunits(chars)
        for i in 1:count
            seed=(seed*3877+29573)%139968; r=seed/139968; j=1
            while j<length(cumulative) && !(r<cumulative[j]); j+=1; end
            write(out,bytes[j])
            if i%60==0 || i==count; write(out,UInt8('\n')); end
        end
    end
    write(out,">TWO IUB ambiguity codes\n")
    randomseq("acgtBDHKMNRSVWY",[0.27,0.12,0.12,0.27,fill(0.02,11)...],3*n)
    write(out,">THREE Homo sapiens frequency\n")
    randomseq("acgt",[0.3029549426680,0.1979883004921,0.1975473066391,0.3015094502008],5*n)
    write(stdout,take!(out))
end
if abspath(PROGRAM_FILE) == @__FILE__; game_main(isempty(ARGS) ? 1000 : parse(Int,ARGS[1])); end

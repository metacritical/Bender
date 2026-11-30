# AI-authored port of the Bender Benchmarks Game regex-redux algorithm.
function game_main()
    raw=read(stdin,String); bases=replace(replace(raw,r">[^\n]*\n"=>""),"\n"=>"")
    patterns=["agggtaaa|tttaccct","[cgt]gggtaaa|tttaccc[acg]","a[act]ggtaaa|tttacc[agt]t","ag[act]gtaaa|tttac[agt]ct","agg[act]taaa|ttta[agt]cct","aggg[acg]aaa|ttt[cgt]ccct","agggt[cgt]aa|tt[acg]accct","agggta[cgt]a|t[acg]taccct","agggtaa[cgt]|[acg]ttaccct"]
    for p in patterns
        println(p," ",length(collect(eachmatch(Regex(p),bases))))
    end
    text=bases
    for (p,r) in [(r"tHa[Nt]","<4>"),(r"aND|caN|Ha[DS]|WaS","<3>"),(r"a[NSt]|BY","<2>"),(r"<[^>]*>","|"),(r"\|[^|][^|]*\|","-")]
        text=replace(text,p=>r)
    end
    println(); println(ncodeunits(raw)); println(ncodeunits(bases)); println(ncodeunits(text))
end
if abspath(PROGRAM_FILE) == @__FILE__; game_main(); end

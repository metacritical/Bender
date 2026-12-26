# AI-authored port of the panel workload using Ruby's regex engine.
raw = STDIN.read
bases = raw.gsub(/>[^\n]*\n|\n/, "")
patterns = %w[
  agggtaaa|tttaccct [cgt]gggtaaa|tttaccc[acg] a[act]ggtaaa|tttacc[agt]t
  ag[act]gtaaa|tttac[agt]ct agg[act]taaa|ttta[agt]cct aggg[acg]aaa|ttt[cgt]ccct
  agggt[cgt]aa|tt[acg]accct agggta[cgt]a|t[acg]taccct agggtaa[cgt]|[acg]ttaccct
]
patterns.each { |pattern| puts "#{pattern} #{bases.scan(Regexp.new(pattern)).length}" }
text = bases.gsub(/tHa[Nt]/, "<4>").gsub(/aND|caN|Ha[DS]|WaS/, "<3>")
text = text.gsub(/a[NSt]|BY/, "<2>").gsub(/<[^>]*>/, "|").gsub(/\|[^|][^|]*\|/, "-")
puts "", raw.length, bases.length, text.length

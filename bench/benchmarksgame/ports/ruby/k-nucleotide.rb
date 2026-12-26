# AI-authored port of the panel's k-mer histogram workload.
def counts(bases, width)
  table = Hash.new(0)
  (bases.length - width + 1).times { |i| table[bases[i, width]] += 1 }
  table
end

bases = ""
active = false
STDIN.each_line do |line|
  if line.start_with?(">")
    active = line.start_with?(">THREE")
  elsif active
    bases << line.chomp
  end
end
bases = bases.upcase
[1, 2].each do |width|
  table = counts(bases, width)
  total = bases.length - width + 1
  table.sort_by { |key, count| [-count, key] }.each do |key, count|
    printf "%s %.3f\n", key, 100.0 * (count.to_f / total)
  end
  puts
end
%w[GGT GGTA GGTATT GGTATTTTAATT GGTATTTTAATTTATAGT].each do |key|
  printf "%d\t%s\n", counts(bases, key.length)[key], key
end

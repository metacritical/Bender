# AI-authored port of the panel's single-threaded FASTA workload.
ALU = "GGCCGGGCGCGGTGGCTCACGCCTGTAATCCCAGCACTTTGGGAGGCCGAGGCGGGCGGATCACCTGAGGTCAGGAGTTCGAGACCAGCCTGGCCAACATGGTGAAACCCCGTCTCTACTAAAAATACAAAAATTAGCCGGGCGTGGTGGCGCGCGCCTGTAATCCCAGCTACTCGGGAGGCTGAGGCAGGAGAATCGCTTGAACCCGGGAGGCGGAGGTTGCAGTGAGCCGAGATCGCGCCACTGCACTCCAGCCTGGGCGACAGAGCGAGACTCCGTCTCAAAAA"

def random_record(count, seed, alphabet, probabilities)
  sum = 0.0
  cumulative = probabilities.map { |p| sum += p }
  while count > 0
    width = [count, 60].min
    line = ""
    width.times do
      seed = (seed * 3877 + 29573) % 139968
      r = seed / 139968.0
      i = 0
      i += 1 while i < cumulative.length - 1 && r >= cumulative[i]
      line << alphabet[i]
    end
    puts line
    count -= width
  end
  seed
end

n = Integer(ARGV.fetch(0, "1000"))
puts ">ONE Homo sapiens alu"
repeat = ALU * (2 + 60 / ALU.length)
position = 0
remaining = 2 * n
while remaining > 0
  width = [remaining, 60].min
  puts repeat[position, width]
  position = (position + width) % ALU.length
  remaining -= width
end
puts ">TWO IUB ambiguity codes"
seed = random_record(3 * n, 42, "acgtBDHKMNRSVWY", [0.27, 0.12, 0.12, 0.27] + [0.02] * 11)
puts ">THREE Homo sapiens frequency"
random_record(5 * n, seed, "acgt", [0.3029549426680, 0.1979883004921, 0.1975473066391, 0.3015094502008])

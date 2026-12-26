# AI-authored functional benchmark port of the suite's explicit FIPS 180-4 implementation.
K = [
  0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
  0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
  0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
  0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
  0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
  0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
  0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
  0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
]
INITIAL = [0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19]
MASK = 0xffffffff

def rotate(value, n)
  ((value >> n) | (value << (32 - n))) & MASK
end

def sha256(message)
  size = message.bytesize
  bytes = message.bytes + [128] + [0] * ((55 - size) % 64)
  7.downto(0) { |i| bytes << ((size * 8) >> (i * 8) & 255) }
  hash = INITIAL.dup
  words = Array.new(64, 0)
  0.step(bytes.length - 1, 64) do |offset|
    16.times do |i|
      j = offset + i * 4
      words[i] = (bytes[j] << 24) | (bytes[j + 1] << 16) | (bytes[j + 2] << 8) | bytes[j + 3]
    end
    16.upto(63) do |i|
      x, y = words[i - 15], words[i - 2]
      s0 = rotate(x, 7) ^ rotate(x, 18) ^ (x >> 3)
      s1 = rotate(y, 17) ^ rotate(y, 19) ^ (y >> 10)
      words[i] = (words[i - 16] + s0 + words[i - 7] + s1) & MASK
    end
    a, b, c, d, e, f, g, h = hash
    64.times do |i|
      s1 = rotate(e, 6) ^ rotate(e, 11) ^ rotate(e, 25)
      choice = (e & f) ^ (~e & g)
      t1 = (h + s1 + choice + K[i] + words[i]) & MASK
      s0 = rotate(a, 2) ^ rotate(a, 13) ^ rotate(a, 22)
      majority = (a & b) ^ (a & c) ^ (b & c)
      t2 = (s0 + majority) & MASK
      a, b, c, d, e, f, g, h = (t1 + t2) & MASK, a, b, c, (d + t1) & MASK, e, f, g
    end
    [a, b, c, d, e, f, g, h].each_with_index { |word, i| hash[i] = (hash[i] + word) & MASK }
  end
  hash.map { |word| format("%08x", word) }.join
end

lines = File.read("data.txt").split("\n").reject { |line| line.empty? }
hashes = ""
Integer(ARGV.fetch(0, "2")).times { lines.each { |line| hashes << sha256(line) } }
puts sha256(lines.join), sha256(hashes)

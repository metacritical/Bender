# AI-authored (agent-generated) Ruby port of bench/benchmarksgame/mandelbrot.ben.
# Same algorithm, loop structure and floating-point operation order as the reference.
# Usage: ruby mandelbrot.rb N
MAX_ITER = 50

def mandel_iter(cr, ci)
  zi = 0.0
  zr = 0.0
  i = 0
  while i < MAX_ITER
    zr2 = zr * zr
    zi2 = zi * zi
    zi = 2.0 * (zr * zi) + ci
    zr = (zr2 - zi2) + cr
    break if zr * zr + zi * zi > 4.0
    i += 1
  end
  i
end

n = (ARGV[0] || "200").to_i
out = String.new(encoding: Encoding::BINARY)
out << "P4\n"
out << "#{n} #{n}\n"
n.times do |y|
  ci = (2.0 * y) / n - 1.0
  byte = 0
  bits = 0
  n.times do |x|
    cr = (2.0 * x) / n - 1.5
    byte = (byte << 1) & 0xFF
    byte |= 1 if mandel_iter(cr, ci) == MAX_ITER
    bits += 1
    if bits == 8
      out << byte.chr
      byte = 0
      bits = 0
    end
  end
  out << ((byte << (8 - bits)) & 0xFF).chr if bits > 0
end
$stdout.binmode
$stdout.write(out)
$stdout.flush

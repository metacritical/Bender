# AI-authored (agent-generated) Ruby port of bench/benchmarksgame/spectralnorm.ben.
# Same power-method loop structure and operation order as the reference.
# Usage: ruby spectralnorm.rb N
def a(i, j)
  t = i + j
  1.0 / ((t * (t + 1)) / 2 + i + 1)
end

def au(n, v, w)
  n.times do |i|
    s = 0.0
    n.times { |j| s += a(i, j) * v[j] }
    w[i] = s
  end
  w
end

def atu(n, v, w)
  n.times do |i|
    s = 0.0
    n.times { |j| s += a(j, i) * v[j] }
    w[i] = s
  end
  w
end

def atau(n, v, w, tmp)
  au(n, v, tmp)
  atu(n, tmp, w)
end

n = (ARGV[0] || "100").to_i
u = Array.new(n, 1.0)
v = Array.new(n, 0.0)
tmp = Array.new(n, 0.0)
10.times do
  atau(n, u, v, tmp)
  atau(n, v, u, tmp)
end
vbv = 0.0
vv = 0.0
n.times do |i|
  vbv += u[i] * v[i]
  vv += v[i] * v[i]
end
puts format("%.9f", Math.sqrt(vbv / vv))

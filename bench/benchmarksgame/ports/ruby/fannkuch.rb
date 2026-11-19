# AI-authored (agent-generated) Ruby port of bench/benchmarksgame/fannkuch.ben.
# Same count-down rotation driver, flip loop and sign-toggled checksum as the reference.
# Usage: ruby fannkuch.rb N
def count_flips(q, perm)
  n = q.length
  n.times { |i| q[i] = perm[i] }
  flips = 0
  k = q[0]
  while k != 0
    i = 0
    j = k
    while i < j
      t = q[i]
      q[i] = q[j]
      q[j] = t
      i += 1
      j -= 1
    end
    flips += 1
    k = q[0]
  end
  flips
end

def fannkuch_core(perm1, count, q, n, out)
  n.times { |i| perm1[i] = i }
  maxflips = 0
  sign = 1
  checksum = 0.0
  r = n
  running = true
  while running
    while r != 1
      count[r - 1] = r
      r -= 1
    end
    flips = count_flips(q, perm1)
    maxflips = flips if flips > maxflips
    checksum += sign * flips
    gen = false
    while !gen && running
      if r == n
        out[0] = maxflips
        gen = true
        running = false
      else
        p0 = perm1[0]
        i = 0
        while i < r
          perm1[i] = perm1[i + 1]
          i += 1
        end
        perm1[r] = p0
        count[r] = count[r] - 1
        if count[r] > 0
          gen = true
        else
          r += 1
        end
      end
    end
    sign = -sign
  end
  checksum
end

n = (ARGV[0] || "7").to_i
perm1 = Array.new(n, 0)
count = Array.new(n, 0)
q = Array.new(n, 0)
out = [0]
checksum = fannkuch_core(perm1, count, q, n, out)
puts checksum.to_i
puts "Pfannkuchen(#{n}) = #{out[0]}"

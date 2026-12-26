# AI-authored from the suite's OpenSimplex 2D reference.
STRETCH = -0.211324865405187
SQUISH = 0.366025403784439
GRADIENT = [5, 2, 2, 5, -5, 2, -2, 5, 5, -2, 2, -5, -5, -2, -2, -5]
MASK = (1 << 64) - 1

def permutation(seed)
  source = (0...256).to_a
  perm = Array.new(256, 0)
  3.times { seed = (seed * 6364136223846793005 + 1442695040888963407) & MASK }
  255.downto(0) do |i|
    seed = (seed * 6364136223846793005 + 1442695040888963407) & MASK
    signed = seed >> 63 == 1 ? seed - (1 << 64) : seed
    index = (signed + 31) % (i + 1)
    perm[i] = source[index]
    source[index] = source[i]
  end
  perm
end

def contribution(perm, xi, yi, dx, dy)
  a = 2.0 - dx * dx - dy * dy
  return 0.0 if a <= 0
  g = perm[(perm[xi & 255] + yi) & 255] & 14
  a *= a
  a * a * (GRADIENT[g] * dx + GRADIENT[g + 1] * dy)
end

def noise(perm, x, y)
  offset = (x + y) * STRETCH
  xs, ys = x + offset, y + offset
  xb, yb = xs.floor, ys.floor
  squish = (xb + yb) * SQUISH
  dx, dy = x - (xb + squish), y - (yb + squish)
  fx, fy = xs - xb, ys - yb
  sum = fx + fy
  value = contribution(perm, xb + 1, yb, dx - 1 - SQUISH, dy - SQUISH)
  value += contribution(perm, xb, yb + 1, dx - SQUISH, dy - 1 - SQUISH)
  if sum <= 1.0
    z = 1.0 - sum
    if z > fx || z > fy
      ex, ey, edx, edy = fx > fy ? [xb + 1, yb - 1, dx - 1, dy + 1] : [xb - 1, yb + 1, dx + 1, dy - 1]
    else
      ex, ey, edx, edy = xb + 1, yb + 1, dx - 1 - 2 * SQUISH, dy - 1 - 2 * SQUISH
    end
  else
    z = 2.0 - sum
    if z < fx || z < fy
      ex, ey, edx, edy = if fx > fy
        [xb + 2, yb, dx - 2 - 2 * SQUISH, dy - 2 * SQUISH]
      else
        [xb, yb + 2, dx - 2 * SQUISH, dy - 2 - 2 * SQUISH]
      end
    else
      ex, ey, edx, edy = xb, yb, dx, dy
    end
    xb += 1
    yb += 1
    dx -= 1 + 2 * SQUISH
    dy -= 1 + 2 * SQUISH
  end
  value += contribution(perm, xb, yb, dx, dy)
  value += contribution(perm, ex, ey, edx, edy)
  value / 47.0
end

total = 0.0
Integer(ARGV.fetch(0, "1")).times do |seed|
  perm = permutation(seed)
  1024.times do |y|
    1024.times { |x| total += noise(perm, x / 64.0, y / 64.0) }
  end
end
printf "%.6f\n", total

# AI-authored Ruby ports of the public-domain Stalin tak.sc and cpstak.sc.
def tak(x, y, z)
  return z unless y < x
  tak(tak(x - 1, y, z), tak(y - 1, z, x), tak(z - 1, x, y))
end

def cps_step(x, y, z, continuation)
  return -> { continuation.call(z) } unless y < x
  lambda do
    cps_step(x - 1, y, z, lambda do |a|
      cps_step(y - 1, z, x, lambda do |b|
        cps_step(z - 1, x, y, ->(c) { cps_step(a, b, c, continuation) })
      end)
    end)
  end
end

def cpstak(x, y, z)
  step = cps_step(x, y, z, ->(value) { value })
  step = step.call while step.is_a?(Proc)
  step
end

case ARGV.fetch(0)
when "tak" then 1000.times { puts tak(18, 12, 6) }
when "cpstak" then 1000.times { puts cpstak(18, 12, 6) }
else raise "expected tak or cpstak"
end

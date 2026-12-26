# AI-authored Julia port of the public-domain Stalin tak.sc.
Base.@noinline function tak(x, y, z)
    y < x ? tak(tak(x - 1, y, z), tak(y - 1, z, x), tak(z - 1, x, y)) : z
end

for _ in 1:1000
    println(tak(Base.inferencebarrier(18), 12, 6))
end

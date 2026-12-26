-- AI-authored Lua port of the public-domain Stalin tak.sc.
local function tak(x, y, z)
  if y < x then
    return tak(tak(x - 1, y, z), tak(y - 1, z, x), tak(z - 1, x, y))
  end
  return z
end

for _ = 1, 1000 do
  print(tak(18, 12, 6))
end

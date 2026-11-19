-- AI-authored (agent-generated) Lua port of bench/benchmarksgame/spectralnorm.ben.
-- Same power-method loop structure and operation order as the reference.
-- Usage: lua spectralnorm.lua N
-- Arrays are 1-based in Lua; the reference's 0-based index i maps to slot i+1.
local function A(i, j)
  local t = i + j
  return 1.0 / ((t * (t + 1)) / 2 + i + 1)
end

local function Au(n, v, w)
  for i = 0, n - 1 do
    local s = 0.0
    for j = 0, n - 1 do s = s + A(i, j) * v[j + 1] end
    w[i + 1] = s
  end
  return w
end

local function Atu(n, v, w)
  for i = 0, n - 1 do
    local s = 0.0
    for j = 0, n - 1 do s = s + A(j, i) * v[j + 1] end
    w[i + 1] = s
  end
  return w
end

local function AtAu(n, v, w, tmp)
  Au(n, v, tmp)
  Atu(n, tmp, w)
  return w
end

local n = math.floor(tonumber(arg and arg[1]) or 100)
local u, v, tmp = {}, {}, {}
for i = 1, n do u[i] = 1.0; v[i] = 0.0; tmp[i] = 0.0 end
for _ = 1, 10 do
  AtAu(n, u, v, tmp)
  AtAu(n, v, u, tmp)
end
local vBv = 0.0
local vv = 0.0
for i = 1, n do
  vBv = vBv + u[i] * v[i]
  vv = vv + v[i] * v[i]
end
print(string.format("%.9f", math.sqrt(vBv / vv)))

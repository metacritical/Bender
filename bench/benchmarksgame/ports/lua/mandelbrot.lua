-- AI-authored (agent-generated) Lua port of bench/benchmarksgame/mandelbrot.ben.
-- Same algorithm, loop structure and floating-point operation order as the reference.
-- Portable across Lua 5.x and LuaJIT (no bit library, no integer division).
-- Usage: lua mandelbrot.lua N
local MAX_ITER = 50

local function mandel_iter(cr, ci)
  local zi = 0.0
  local zr = 0.0
  local i = 0
  while i < MAX_ITER do
    local zr2 = zr * zr
    local zi2 = zi * zi
    zi = 2.0 * (zr * zi) + ci
    zr = (zr2 - zi2) + cr
    if zr * zr + zi * zi > 4.0 then break end
    i = i + 1
  end
  return i
end

local n = math.floor(tonumber(arg and arg[1]) or 200)
local parts = {}
parts[#parts + 1] = "P4\n"
parts[#parts + 1] = string.format("%d %d\n", n, n)
local pow2 = { [0] = 1, 2, 4, 8, 16, 32, 64, 128 }
for y = 0, n - 1 do
  local ci = (2.0 * y) / n - 1.0
  local byte = 0
  local bits = 0
  for x = 0, n - 1 do
    local cr = (2.0 * x) / n - 1.5
    byte = (byte * 2) % 256
    if mandel_iter(cr, ci) == MAX_ITER then
      byte = byte + 1
    end
    bits = bits + 1
    if bits == 8 then
      parts[#parts + 1] = string.char(byte)
      byte = 0
      bits = 0
    end
  end
  if bits > 0 then
    parts[#parts + 1] = string.char((byte * pow2[8 - bits]) % 256)
  end
end
io.stdout:write(table.concat(parts))
io.stdout:flush()

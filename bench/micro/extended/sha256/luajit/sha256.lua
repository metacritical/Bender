-- AI-authored (agent-generated) pure-Lua SHA-256 (FIPS 180-4) for LuaJIT
-- (uses the bundled `bit` library), implementing the sha256 benchmark workload
-- (workload defined by this suite): for ROUNDS
-- rounds, for each line of data.txt append hex(sha256(line)) to allHash; then
-- print hex(sha256(all lines concatenated)) and hex(sha256(allHash)).
-- Usage: luajit sha256.lua ROUNDS     (reads data.txt from the cwd)
local bit = require("bit")
local band, bor, bxor, bnot, rshift, lshift, ror, tobit =
  bit.band, bit.bor, bit.bxor, bit.bnot, bit.rshift, bit.lshift, bit.ror, bit.tobit
local K = {
  0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
  0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
  0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
  0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
  0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
  0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
  0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
  0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 }
for i = 1, 64 do K[i] = tobit(K[i]) end
local sbyte, sformat, srep, schar = string.byte, string.format, string.rep, string.char

local function be32(x) return schar(band(rshift(x, 24), 255), band(rshift(x, 16), 255), band(rshift(x, 8), 255), band(x, 255)) end

local function sha256_hex(msg)
  local n = #msg
  msg = msg .. "\128" .. srep("\0", (55 - n) % 64) .. be32(math.floor(n / 536870912)) .. be32(n * 8 % 4294967296)
  local h0, h1, h2, h3, h4, h5, h6, h7 = tobit(0x6a09e667), tobit(0xbb67ae85), tobit(0x3c6ef372), tobit(0xa54ff53a),
    tobit(0x510e527f), tobit(0x9b05688c), tobit(0x1f83d9ab), tobit(0x5be0cd19)
  local w = {}
  for off = 1, #msg, 64 do
    for i = 0, 15 do
      local p = off + 4 * i
      local b1, b2, b3, b4 = sbyte(msg, p, p + 3)
      w[i] = bor(lshift(b1, 24), lshift(b2, 16), lshift(b3, 8), b4)
    end
    for i = 16, 63 do
      local x, y = w[i - 15], w[i - 2]
      local s0 = bxor(ror(x, 7), ror(x, 18), rshift(x, 3))
      local s1 = bxor(ror(y, 17), ror(y, 19), rshift(y, 10))
      w[i] = tobit(w[i - 16] + s0 + w[i - 7] + s1)
    end
    local a, b, c, d, e, f, g, h = h0, h1, h2, h3, h4, h5, h6, h7
    for i = 0, 63 do
      local S1 = bxor(ror(e, 6), ror(e, 11), ror(e, 25))
      local ch = bxor(band(e, f), band(bnot(e), g))
      local t1 = tobit(h + S1 + ch + K[i + 1] + w[i])
      local S0 = bxor(ror(a, 2), ror(a, 13), ror(a, 22))
      local maj = bxor(band(a, b), band(a, c), band(b, c))
      local t2 = tobit(S0 + maj)
      h = g; g = f; f = e; e = tobit(d + t1); d = c; c = b; b = a; a = tobit(t1 + t2)
    end
    h0 = tobit(h0 + a); h1 = tobit(h1 + b); h2 = tobit(h2 + c); h3 = tobit(h3 + d)
    h4 = tobit(h4 + e); h5 = tobit(h5 + f); h6 = tobit(h6 + g); h7 = tobit(h7 + h)
  end
  return sformat("%08x%08x%08x%08x%08x%08x%08x%08x", h0 % 4294967296, h1 % 4294967296, h2 % 4294967296,
    h3 % 4294967296, h4 % 4294967296, h5 % 4294967296, h6 % 4294967296, h7 % 4294967296)
end

local rounds = tonumber(arg and arg[1]) or 2
local f = assert(io.open("data.txt", "rb"))
local text = f:read("*a")
f:close()
local lines = {}
for line in text:gmatch("[^\n]+") do lines[#lines + 1] = line end
local all = {}
for _ = 1, rounds do
  for i = 1, #lines do all[#all + 1] = sha256_hex(lines[i]) end
end
print(sha256_hex(table.concat(lines)))
print(sha256_hex(table.concat(all)))

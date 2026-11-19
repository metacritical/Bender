-- AI-authored (agent-generated) Lua port of bench/benchmarksgame/fannkuch.ben.
-- Same count-down rotation driver, flip loop and sign-toggled checksum as the reference.
-- Arrays are 0-based in the reference; slot i is stored at Lua index i+1.
-- Usage: lua fannkuch.lua N
local function count_flips(q, perm, n)
  for i = 0, n - 1 do q[i + 1] = perm[i + 1] end
  local flips = 0
  local k = q[1]
  while k ~= 0 do
    local i = 0
    local j = k
    while i < j do
      local t = q[i + 1]
      q[i + 1] = q[j + 1]
      q[j + 1] = t
      i = i + 1
      j = j - 1
    end
    flips = flips + 1
    k = q[1]
  end
  return flips
end

local function fannkuch_core(perm1, count, q, n, out)
  for i = 0, n - 1 do perm1[i + 1] = i end
  local maxflips = 0
  local sign = 1
  local checksum = 0.0
  local r = n
  local running = true
  while running do
    while r ~= 1 do
      count[r] = r      -- count[r - 1] (0-based) lives at Lua index r
      r = r - 1
    end
    local flips = count_flips(q, perm1, n)
    if flips > maxflips then maxflips = flips end
    checksum = checksum + sign * flips
    local gen = false
    while (not gen) and running do
      if r == n then
        out[1] = maxflips
        gen = true
        running = false
      else
        local p0 = perm1[1]
        local i = 0
        while i < r do
          perm1[i + 1] = perm1[i + 2]
          i = i + 1
        end
        perm1[r + 1] = p0
        count[r + 1] = count[r + 1] - 1
        if count[r + 1] > 0 then
          gen = true
        else
          r = r + 1
        end
      end
    end
    sign = -sign
  end
  return checksum
end

local n = math.floor(tonumber(arg and arg[1]) or 7)
local perm1, count, q, out = {}, {}, {}, {}
for i = 1, n do perm1[i] = 0; count[i] = 0; q[i] = 0 end
out[1] = 0
local checksum = fannkuch_core(perm1, count, q, n, out)
print(string.format("%d", checksum))
print(string.format("Pfannkuchen(%d) = %d", n, out[1]))

-- AI-authored translation (agent-generated) of the single-threaded
-- fannkuch-redux algorithm (count-down rotation driver; same as
-- bench/algorithm/fannkuch-redux/1.rs of Programming-Language-Benchmarks).
-- Portable across Lua 5.x and LuaJIT.  Usage: lua fannkuch-redux.lua N
local function fannkuch(n)
  local perm1, count, perm = {}, {}, {}
  for i = 0, n - 1 do perm1[i] = i; count[i] = 0; perm[i] = 0 end
  local maxflips, checksum, permcount, r = 0, 0, 0, n
  while true do
    while r ~= 1 do count[r - 1] = r; r = r - 1 end
    for i = 0, n - 1 do perm[i] = perm1[i] end
    local flips = 0
    local k = perm[0]
    while k ~= 0 do
      local i, j = 0, k
      while i < j do perm[i], perm[j] = perm[j], perm[i]; i = i + 1; j = j - 1 end
      flips = flips + 1
      k = perm[0]
    end
    if flips > maxflips then maxflips = flips end
    if permcount % 2 == 0 then checksum = checksum + flips else checksum = checksum - flips end
    while true do
      if r == n then return checksum, maxflips end
      local p0 = perm1[0]
      for i = 0, r - 1 do perm1[i] = perm1[i + 1] end
      perm1[r] = p0
      count[r] = count[r] - 1
      if count[r] > 0 then break end
      r = r + 1
    end
    permcount = permcount + 1
  end
end

local n = tonumber(arg and arg[1]) or 7
local c, m = fannkuch(n)
io.write(string.format("%d\nPfannkuchen(%d) = %d\n", c, n, m))

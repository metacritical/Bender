-- AI-authored translation (agent-generated) of bench/algorithm/nsieve/1.py /
-- 1.c (Programming-Language-Benchmarks): sieve of Eratosthenes over
-- 10000<<n, 10000<<(n-1), 10000<<(n-2) flags.  Portable Lua 5.x / LuaJIT.
-- Usage: lua nsieve.lua N
local function nsieve(m)
  local flags = {}
  for i = 0, m - 1 do flags[i] = true end
  local count = 0
  for i = 2, m - 1 do
    if flags[i] then
      count = count + 1
      for j = i + i, m - 1, i do flags[j] = false end
    end
  end
  io.write(string.format("Primes up to %8d %8d\n", m, count))
end

local n = tonumber(arg and arg[1]) or 4
for i = 0, 2 do nsieve(math.floor(10000 * 2 ^ (n - i))) end

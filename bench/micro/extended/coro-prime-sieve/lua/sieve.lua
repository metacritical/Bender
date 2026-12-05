-- AI-authored (agent-generated) Lua translation of the coro-prime-sieve benchmark.  It replaces the vendored PLB
-- Lua program, whose pull-chain of nested coroutine.resume calls overflows Lua's C-stack limit (about 195 nested
-- coroutines, LUAI_MAXCCALLS 200) and so cannot run beyond ~190 primes.  Same dataflow as the other languages -
-- one coroutine per prime found, every candidate flows through the filters in order - but driven by a flat loop
-- (each filter coroutine is resumed from the main loop, nesting depth 1) instead of nested resumes.
-- Usage: lua sieve.lua N   (prints N primes)
local n = tonumber(arg and arg[1]) or 1000

local function make_filter(prime)
  return coroutine.wrap(function(v)
    while true do
      if v % prime ~= 0 then v = coroutine.yield(v) else v = coroutine.yield(nil) end
    end
  end)
end

local filters, nf = {}, 0
local out, no = {}, 0
local i = 2
while no < n do
  local v = i
  for k = 1, nf do
    v = filters[k](v)
    if not v then break end
  end
  if v then
    no = no + 1
    out[no] = v
    nf = nf + 1
    filters[nf] = make_filter(v)
  end
  i = i + 1
end
io.write(table.concat(out, "\n"), "\n")

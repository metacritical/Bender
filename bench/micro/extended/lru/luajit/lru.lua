-- AI-authored translation (agent-generated) of the LRU benchmark workload of
-- Programming-Language-Benchmarks (bench/algorithm/lru/1.py, 1.go, ...):
-- two LCG streams, put of one stream's key, get of the other's, count
-- hits/misses.  Hash table + intrusive doubly linked list (like the Go
-- container/list version).  Portable Lua 5.x / LuaJIT: the LCG product exceeds
-- 2^53, so it is computed exactly by splitting the seed into 16-bit halves.
-- Usage: lua lru.lua SIZE N
local A, C = 1103515245, 12345
local floor = math.floor

local function lcg(seed)
  local hi = floor(seed / 65536)
  local lo = seed % 65536
  local t = ((A * hi) % 32768) * 65536 + A * lo + C
  return t % 2147483648
end

local size = tonumber(arg and arg[1]) or 100
local n = tonumber(arg and arg[2]) or 1000
local mod = size * 10

local map = {}          -- key -> node {key, value, prev, next}
local head, tail, len = nil, nil, 0

local function unlink(node)
  local p, nx = node.prev, node.next
  if p then p.next = nx else head = nx end
  if nx then nx.prev = p else tail = p end
end
local function push_back(node)
  node.prev = tail; node.next = nil
  if tail then tail.next = node else head = node end
  tail = node
end
local function touch(node)
  if tail ~= node then unlink(node); push_back(node) end
end
local function get(key)
  local node = map[key]
  if not node then return nil end
  touch(node)
  return node.value
end
local function put(key, value)
  local node = map[key]
  if node then node.value = value; touch(node); return end
  if len == size then
    local old = head
    unlink(old)
    map[old.key] = nil
    len = len - 1
  end
  node = { key = key, value = value }
  map[key] = node
  push_back(node)
  len = len + 1
end

local s0, s1, hit, missed = 0, 1, 0, 0
for _ = 1, n do
  s0 = lcg(s0)
  local n0 = s0 % mod
  put(n0, n0)
  s1 = lcg(s1)
  local n1 = s1 % mod
  if get(n1) == nil then missed = missed + 1 else hit = hit + 1 end
end
io.write(string.format("%d\n%d\n", hit, missed))

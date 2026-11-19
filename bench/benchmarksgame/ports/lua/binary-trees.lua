-- AI-authored (agent-generated) Lua port of bench/benchmarksgame/binary-trees.ben.
-- Same two-slot node shape and allocation/walk pattern as the reference.
-- Usage: lua binary-trees.lua N
local function bottom_up_tree(depth)
  if depth == 0 then return { false, false } end
  local node = {}
  node[1] = bottom_up_tree(depth - 1)
  node[2] = bottom_up_tree(depth - 1)
  return node
end

local function item_check(tree)
  if tree[1] then
    return 1 + item_check(tree[1]) + item_check(tree[2])
  end
  return 1
end

local n = math.floor(tonumber(arg and arg[1]) or 10)
local min_depth = 4
local max_depth = (min_depth > n) and min_depth or n
local stretch_depth = max_depth + 1

local stretch = bottom_up_tree(stretch_depth)
print(string.format("stretch tree of depth %d\t check: %d", stretch_depth, item_check(stretch)))
stretch = nil

local long_lived = bottom_up_tree(max_depth)

local d = min_depth
while d <= max_depth do
  local iterations = 2 ^ (max_depth - d + min_depth)
  local check = 0
  for _ = 1, iterations do
    check = check + item_check(bottom_up_tree(d))
  end
  print(string.format("%d\t trees of depth %d\t check: %d", iterations, d, check))
  d = d + 2
end

print(string.format("long lived tree of depth %d\t check: %d", max_depth, item_check(long_lived)))

-- AI-authored (agent-generated) LuaJIT translation of opensimplex/c/opensimplex.c, itself an
-- AI-authored implementation of Kurt Spencer's public-domain OpenSimplex noise algorithm
-- (https://gist.github.com/KdotJPG/b1270127455a94ac5d19).  Written fresh from that C file; no
-- third-party source is copied.  The 64-bit LCG uses FFI uint64_t/int64_t cdata; the grid loop is
-- plain doubles and the `bit` library.   Usage: luajit opensimplex.lua PASSES
local ffi = require("ffi")
local band, floor = bit.band, math.floor
local STRETCH, SQUISH, NORM = -0.211324865405187, 0.366025403784439, 47.0
local GRAD = { 5, 2, 2, 5, -5, 2, -2, 5, 5, -2, 2, -5, -5, -2, -2, -5 }   -- 1-based
local perm = {}                                                           -- perm[i+1] = C perm[i]

local function seed_perm(seed)
  local src = {}
  for i = 0, 255 do src[i] = i end
  local s = ffi.new("uint64_t", seed)
  for _ = 1, 3 do s = s * 6364136223846793005ULL + 1442695040888963407ULL end
  for i = 255, 0, -1 do
    s = s * 6364136223846793005ULL + 1442695040888963407ULL
    local sv = ffi.cast("int64_t", s) + 31LL
    local r = tonumber(sv % (i + 1))
    if r < 0 then r = r + i + 1 end                -- same fix-up as the C code
    perm[i + 1] = src[r]
    src[r] = src[i]
  end
end

local function contrib(xi, yi, dx, dy)
  local a = 2.0 - dx * dx - dy * dy
  if a <= 0 then return 0.0 end
  local g = band(perm[band(perm[band(xi, 255) + 1] + yi, 255) + 1], 14)
  a = a * a
  return a * a * (GRAD[g + 1] * dx + GRAD[g + 2] * dy)
end

local function noise2(x, y)
  local so = (x + y) * STRETCH
  local xs, ys = x + so, y + so
  local xb, yb = floor(xs), floor(ys)
  local sq = (xb + yb) * SQUISH
  local dx0, dy0 = x - (xb + sq), y - (yb + sq)
  local fx, fy = xs - xb, ys - yb
  local sum = fx + fy
  local v = 0.0
  v = v + contrib(xb + 1, yb, dx0 - 1 - SQUISH, dy0 - 0 - SQUISH)
  v = v + contrib(xb, yb + 1, dx0 - 0 - SQUISH, dy0 - 1 - SQUISH)
  local ex, ey, edx, edy
  if sum <= 1 then
    local z = 1 - sum
    if z > fx or z > fy then
      if fx > fy then ex, ey, edx, edy = xb + 1, yb - 1, dx0 - 1, dy0 + 1
      else ex, ey, edx, edy = xb - 1, yb + 1, dx0 + 1, dy0 - 1 end
    else
      ex, ey = xb + 1, yb + 1
      edx, edy = dx0 - 1 - 2 * SQUISH, dy0 - 1 - 2 * SQUISH
    end
  else
    local z = 2 - sum
    if z < fx or z < fy then
      if fx > fy then ex, ey, edx, edy = xb + 2, yb, dx0 - 2 - 2 * SQUISH, dy0 - 2 * SQUISH
      else ex, ey, edx, edy = xb, yb + 2, dx0 - 2 * SQUISH, dy0 - 2 - 2 * SQUISH end
    else
      ex, ey, edx, edy = xb, yb, dx0, dy0
    end
    xb, yb = xb + 1, yb + 1
    dx0 = dx0 - 1 - 2 * SQUISH
    dy0 = dy0 - 1 - 2 * SQUISH
  end
  v = v + contrib(xb, yb, dx0, dy0)
  v = v + contrib(ex, ey, edx, edy)
  return v / NORM
end

local passes = tonumber(arg[1]) or 1
local total = 0.0
for p = 0, passes - 1 do
  seed_perm(p)
  for y = 0, 1023 do
    for x = 0, 1023 do
      total = total + noise2(x / 64.0, y / 64.0)
    end
  end
end
print(string.format("%.6f", total))

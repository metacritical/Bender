-- AI-authored (agent-generated) Lua implementation of the OpenSimplex 2D noise benchmark
-- (algorithm: OpenSimplex noise by Kurt Spencer, public domain
-- https://gist.github.com/KdotJPG/b1270127455a94ac5d19).
-- LuaJIT variant: the 64-bit wrapping seed LCG uses ffi int64_t, `&` uses the bit library.
-- Usage: lua opensimplex.lua PASSES     -> prints sum, 6 decimals
local ffi = require('ffi')
local band = require('bit').band
local STRETCH = -0.211324865405187
local SQUISH = 0.366025403784439
local NORM = 47.0
local GRAD = { [0]=5, 2, 2, 5, -5, 2, -2, 5, 5, -2, 2, -5, -5, -2, -2, -5 }

local function make_perm(seed)
  local c1 = ffi.cast('int64_t', 0x5851F42D) * 4294967296LL + ffi.cast('int64_t', 0x4C957F2D)
  local c2 = ffi.cast('int64_t', 0x14057B7E) * 4294967296LL + ffi.cast('int64_t', 0xF767814F)
  local perm, source = {}, {}
  for i = 0, 255 do source[i] = i end
  local s = ffi.cast('int64_t', seed)
  for _ = 1, 3 do s = s * c1 + c2 end
  for i = 255, 0, -1 do
    s = s * c1 + c2
    local r = tonumber((s + 31) % (i + 1))   -- int64 % truncates like C/Java
    if r < 0 then r = r + i + 1 end
    perm[i] = source[r]
    source[r] = source[i]
  end
  return perm
end

local floor, trunc = math.floor, function(x) if x >= 0 then return math.floor(x) else return math.ceil(x) end end

local function new_noise(perm)
  local function extrapolate(xsb, ysb, dx, dy)
    local index = band(perm[band(perm[band(xsb, 0xFF)] + ysb, 0xFF)], 0x0E)
    return GRAD[index] * dx + GRAD[index + 1] * dy
  end
  return function(x, y)
    local stretch_offset = (x + y) * STRETCH
    local xs, ys = x + stretch_offset, y + stretch_offset
    local xsb, ysb = floor(xs), floor(ys)
    local squish_offset = (xsb + ysb) * SQUISH
    local xb, yb = xsb + squish_offset, ysb + squish_offset
    local xins, yins = xs - xsb, ys - ysb
    local in_sum = xins + yins
    local dx0, dy0 = x - xb, y - yb
    local dx_ext, dy_ext, xsv_ext, ysv_ext
    local value = 0.0
    local dx1, dy1 = dx0 - 1 - SQUISH, dy0 - 0 - SQUISH
    local attn1 = 2 - dx1 * dx1 - dy1 * dy1
    if attn1 > 0 then attn1 = attn1 * attn1; value = value + attn1 * attn1 * extrapolate(xsb + 1, ysb + 0, dx1, dy1) end
    local dx2, dy2 = dx0 - 0 - SQUISH, dy0 - 1 - SQUISH
    local attn2 = 2 - dx2 * dx2 - dy2 * dy2
    if attn2 > 0 then attn2 = attn2 * attn2; value = value + attn2 * attn2 * extrapolate(xsb + 0, ysb + 1, dx2, dy2) end
    if in_sum <= 1 then
      local zins = 1 - in_sum
      if zins > xins or zins > yins then
        if xins > yins then
          xsv_ext, ysv_ext, dx_ext, dy_ext = xsb + 1, ysb - 1, dx0 - 1, dy0 + 1
        else
          xsv_ext, ysv_ext, dx_ext, dy_ext = xsb - 1, ysb + 1, dx0 + 1, dy0 - 1
        end
      else
        xsv_ext, ysv_ext = xsb + 1, ysb + 1
        dx_ext, dy_ext = dx0 - 1 - 2 * SQUISH, dy0 - 1 - 2 * SQUISH
      end
    else
      local zins = 2 - in_sum
      if zins < xins or zins < yins then
        if xins > yins then
          xsv_ext, ysv_ext = xsb + 2, ysb + 0
          dx_ext, dy_ext = dx0 - 2 - 2 * SQUISH, dy0 + 0 - 2 * SQUISH
        else
          xsv_ext, ysv_ext = xsb + 0, ysb + 2
          dx_ext, dy_ext = dx0 + 0 - 2 * SQUISH, dy0 - 2 - 2 * SQUISH
        end
      else
        dx_ext, dy_ext, xsv_ext, ysv_ext = dx0, dy0, xsb, ysb
      end
      xsb, ysb = xsb + 1, ysb + 1
      dx0, dy0 = dx0 - 1 - 2 * SQUISH, dy0 - 1 - 2 * SQUISH
    end
    local attn0 = 2 - dx0 * dx0 - dy0 * dy0
    if attn0 > 0 then attn0 = attn0 * attn0; value = value + attn0 * attn0 * extrapolate(xsb, ysb, dx0, dy0) end
    local attn_ext = 2 - dx_ext * dx_ext - dy_ext * dy_ext
    if attn_ext > 0 then attn_ext = attn_ext * attn_ext; value = value + attn_ext * attn_ext * extrapolate(xsv_ext, ysv_ext, dx_ext, dy_ext) end
    return value / NORM
  end
end

local passes = tonumber(arg and arg[1]) or 1
local result = 0.0
for p = 0, passes - 1 do
  local noise = new_noise(make_perm(p))
  for y = 0, 1023 do
    local sy = y / 64
    for x = 0, 1023 do result = result + noise(x / 64, sy) end
  end
end
io.write(string.format("%.6f\n", result))

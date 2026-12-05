-- AI-authored (agent-generated) LuaJIT implementation of the json-serde benchmark (workload of PLB's
-- bench/algorithm/json-serde programs; same structure as the Bender and C ports).  Contains its own
-- small RFC 8259 parser and compact serializer (no JSON library).  Objects keep insertion order:
-- {keys = {...}, vals = {...}}; arrays are plain 1-based tables; null is the NULL sentinel.
-- Numbers print as integers when integral and < 1e15, else the shortest of %.15g/%.16g/%.17g that
-- round-trips.  KNOWN NON-EQUIVALENCE: reference programs print md5 of the serialisations; this
-- program prints the two serialisations (one per line) and the harness md5s them.
-- Usage: luajit json_serde.lua NAME N   (reads NAME.json from the cwd)
local find, sub, byte, char, format = string.find, string.sub, string.byte, string.char, string.format
local concat, floor, abs = table.concat, math.floor, math.abs
local NULL = {}
local rshift, band = bit.rshift, bit.band

local function utf8char(cp)
  if cp < 0x80 then return char(cp)
  elseif cp < 0x800 then return char(0xC0 + rshift(cp, 6), 0x80 + band(cp, 63))
  elseif cp < 0x10000 then return char(0xE0 + rshift(cp, 12), 0x80 + band(rshift(cp, 6), 63), 0x80 + band(cp, 63))
  end
  return char(0xF0 + rshift(cp, 18), 0x80 + band(rshift(cp, 12), 63), 0x80 + band(rshift(cp, 6), 63), 0x80 + band(cp, 63))
end

local ESC = { n = "\n", t = "\t", r = "\r", b = "\b", f = "\f" }
local parse_value

local function skip(s, i)
  local _, e = find(s, "^[ \n\r\t]*", i)
  return e + 1
end

local function parse_string(s, i)          -- s[i] == '"'
  local j = find(s, '["\\]', i + 1)
  if byte(s, j) == 34 then return sub(s, i + 1, j - 1), j + 1 end
  local parts, start = {}, i + 1
  while true do
    j = find(s, '["\\]', start)
    parts[#parts + 1] = sub(s, start, j - 1)
    if byte(s, j) == 34 then return concat(parts), j + 1 end
    local e = sub(s, j + 1, j + 1)
    if e == "u" then
      local cp = tonumber(sub(s, j + 2, j + 5), 16)
      j = j + 6
      if cp >= 0xD800 and cp < 0xDC00 and sub(s, j, j + 1) == "\\u" then
        local lo = tonumber(sub(s, j + 2, j + 5), 16)
        cp = 0x10000 + (cp - 0xD800) * 1024 + (lo - 0xDC00)
        j = j + 6
      end
      parts[#parts + 1] = utf8char(cp)
      start = j
    else
      parts[#parts + 1] = ESC[e] or e
      start = j + 2
    end
  end
end

function parse_value(s, i)
  i = skip(s, i)
  local c = byte(s, i)
  if c == 123 then                          -- {
    local keys, vals, n = {}, {}, 0
    i = skip(s, i + 1)
    if byte(s, i) == 125 then return { keys = keys, vals = vals }, i + 1 end
    while true do
      i = skip(s, i)
      local k
      k, i = parse_string(s, i)
      i = skip(s, i) + 1                    -- ':'
      local v
      v, i = parse_value(s, i)
      n = n + 1
      keys[n], vals[n] = k, v
      i = skip(s, i)
      local d = byte(s, i)
      i = i + 1
      if d ~= 44 then return { keys = keys, vals = vals }, i end
    end
  elseif c == 91 then                       -- [
    local arr, n = {}, 0
    i = skip(s, i + 1)
    if byte(s, i) == 93 then return arr, i + 1 end
    while true do
      local v
      v, i = parse_value(s, i)
      n = n + 1
      arr[n] = v
      i = skip(s, i)
      local d = byte(s, i)
      i = i + 1
      if d ~= 44 then return arr, i end
    end
  elseif c == 34 then return parse_string(s, i)
  elseif c == 116 then return true, i + 4
  elseif c == 102 then return false, i + 5
  elseif c == 110 then return NULL, i + 4
  end
  local _, e = find(s, "^[-+0-9.eE]+", i)
  return tonumber(sub(s, i, e)) + 0.0, e + 1
end

local function put_string(out, n, s)
  n = n + 1
  if find(s, '[%c"\\]') then
    s = s:gsub('[%c"\\]', function(c)
      if c == '"' then return '\\"' elseif c == "\\" then return "\\\\"
      elseif c == "\n" then return "\\n" elseif c == "\t" then return "\\t"
      elseif c == "\r" then return "\\r" end
      return format("\\u%04x", byte(c))
    end)
  end
  out[n] = '"' .. s .. '"'
  return n
end

local function number_text(x)
  if x == floor(x) and abs(x) < 1e15 then return format("%d", x) end
  local r = format("%.15g", x)
  if tonumber(r) ~= x then r = format("%.16g", x) end
  if tonumber(r) ~= x then r = format("%.17g", x) end
  return r
end

local function ser(out, n, v)
  local t = type(v)
  if t == "number" then n = n + 1; out[n] = number_text(v)
  elseif t == "string" then n = put_string(out, n, v)
  elseif v == true then n = n + 1; out[n] = "true"
  elseif v == false then n = n + 1; out[n] = "false"
  elseif v == NULL then n = n + 1; out[n] = "null"
  elseif v.keys then
    n = n + 1; out[n] = "{"
    local keys, vals = v.keys, v.vals
    for i = 1, #keys do
      if i > 1 then n = n + 1; out[n] = "," end
      n = put_string(out, n, keys[i])
      n = n + 1; out[n] = ":"
      n = ser(out, n, vals[i])
    end
    n = n + 1; out[n] = "}"
  else
    n = n + 1; out[n] = "["
    for i = 1, #v do
      if i > 1 then n = n + 1; out[n] = "," end
      n = ser(out, n, v[i])
    end
    n = n + 1; out[n] = "]"
  end
  return n
end

local function serialize(v)
  local out = {}
  ser(out, 0, v)
  return concat(out)
end

local name = arg[1] or "sample"
local n = tonumber(arg[2]) or 10
local f = assert(io.open(name .. ".json", "rb"))
local text = f:read("*a")
f:close()
print(serialize((parse_value(text, 1))))
local list = {}
for i = 1, n do list[i] = (parse_value(text, 1)) end
print(serialize(list))

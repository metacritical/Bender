# AI-authored (agent-generated) Julia implementation of the json-serde benchmark (workload of PLB's
# bench/algorithm/json-serde programs; same structure as the Bender and C ports).  Own small RFC 8259
# parser and compact serializer (no JSON.jl).  Objects keep insertion order (Obj holds parallel key/value
# vectors); null is `nothing`.  Numbers print as integers when integral and < 1e15, else the shortest of
# %.15g/%.16g/%.17g that round-trips.  KNOWN NON-EQUIVALENCE: reference programs print md5 of the
# serialisations; this program prints the two serialisations (one per line) and the harness md5s them.
# Usage: julia json_serde.jl NAME N   (reads NAME.json from the cwd)
using Printf

struct Obj
    keys::Vector{String}
    vals::Vector{Any}
end

@inline isws(c::UInt8) = c == 0x20 || c == 0x0a || c == 0x0d || c == 0x09
@inline function skipws(s::Vector{UInt8}, i::Int)
    while isws(s[i]); i += 1; end
    return i
end

function parse_string(s::Vector{UInt8}, i::Int)
    j = i + 1
    while s[j] != 0x22 && s[j] != 0x5c; j += 1; end
    s[j] == 0x22 && return String(s[i+1:j-1]), j + 1
    buf = UInt8[]
    append!(buf, @view s[i+1:j-1])
    while true
        c = s[j]
        if c == 0x22
            return String(buf), j + 1
        elseif c == 0x5c
            e = s[j+1]
            if e == UInt8('n'); push!(buf, 0x0a)
            elseif e == UInt8('t'); push!(buf, 0x09)
            elseif e == UInt8('r'); push!(buf, 0x0d)
            elseif e == UInt8('b'); push!(buf, 0x08)
            elseif e == UInt8('f'); push!(buf, 0x0c)
            elseif e == UInt8('u')
                cp = parse(UInt32, String(s[j+2:j+5]); base = 16)
                j += 4
                if 0xD800 <= cp < 0xDC00 && s[j+2] == 0x5c && s[j+3] == UInt8('u')
                    lo = parse(UInt32, String(s[j+4:j+7]); base = 16)
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00)
                    j += 6
                end
                append!(buf, codeunits(string(Char(cp))))
            else
                push!(buf, e)
            end
            j += 2
        else
            push!(buf, c); j += 1
        end
    end
end

function parse_value(s::Vector{UInt8}, i::Int)
    i = skipws(s, i)
    c = s[i]
    if c == UInt8('{')
        keys = String[]; vals = Any[]
        i = skipws(s, i + 1)
        s[i] == UInt8('}') && return Obj(keys, vals), i + 1
        while true
            i = skipws(s, i)
            k, i = parse_string(s, i)
            i = skipws(s, i) + 1
            v, i = parse_value(s, i)
            push!(keys, k); push!(vals, v)
            i = skipws(s, i)
            d = s[i]; i += 1
            d != UInt8(',') && return Obj(keys, vals), i
        end
    elseif c == UInt8('[')
        arr = Any[]
        i = skipws(s, i + 1)
        s[i] == UInt8(']') && return arr, i + 1
        while true
            v, i = parse_value(s, i)
            push!(arr, v)
            i = skipws(s, i)
            d = s[i]; i += 1
            d != UInt8(',') && return arr, i
        end
    elseif c == UInt8('"')
        return parse_string(s, i)
    elseif c == UInt8('t'); return true, i + 4
    elseif c == UInt8('f'); return false, i + 5
    elseif c == UInt8('n'); return nothing, i + 4
    end
    j = i
    while j <= length(s) && (s[j] in UInt8('0'):UInt8('9') || s[j] == UInt8('-') || s[j] == UInt8('+') ||
                             s[j] == UInt8('.') || s[j] == UInt8('e') || s[j] == UInt8('E'))
        j += 1
    end
    return parse(Float64, String(s[i:j-1])), j
end

function put_string(io::IOBuffer, s::String)
    write(io, '"')
    for c in codeunits(s)
        if c == 0x22; write(io, "\\\"")
        elseif c == 0x5c; write(io, "\\\\")
        elseif c == 0x0a; write(io, "\\n")
        elseif c == 0x09; write(io, "\\t")
        elseif c == 0x0d; write(io, "\\r")
        elseif c < 0x20; write(io, @sprintf("\\u%04x", c))
        else write(io, c)
        end
    end
    write(io, '"')
end

function put_number(io::IOBuffer, x::Float64)
    if x == floor(x) && abs(x) < 1e15
        print(io, Int64(x))
        return
    end
    r = @sprintf("%.15g", x)
    parse(Float64, r) != x && (r = @sprintf("%.16g", x))
    parse(Float64, r) != x && (r = @sprintf("%.17g", x))
    write(io, r)
end

function ser(io::IOBuffer, v)
    if v isa Float64; put_number(io, v)
    elseif v isa String; put_string(io, v)
    elseif v === true; write(io, "true")
    elseif v === false; write(io, "false")
    elseif v === nothing; write(io, "null")
    elseif v isa Obj
        write(io, '{')
        for i in eachindex(v.keys)
            i > 1 && write(io, ',')
            put_string(io, v.keys[i]); write(io, ':'); ser(io, v.vals[i])
        end
        write(io, '}')
    else
        write(io, '[')
        for i in eachindex(v)
            i > 1 && write(io, ',')
            ser(io, v[i])
        end
        write(io, ']')
    end
end

function serialize(v)
    io = IOBuffer()
    ser(io, v)
    return take!(io)
end

function main()
    name = length(ARGS) > 0 ? ARGS[1] : "sample"
    n = length(ARGS) > 1 ? parse(Int, ARGS[2]) : 10
    text = read(name * ".json")
    push!(text, 0x20)                     # sentinel so scanners never run off the end
    data, _ = parse_value(text, 1)
    out = stdout
    write(out, serialize(data)); write(out, '\n')
    list = Any[]
    for _ in 1:n
        v, _ = parse_value(text, 1)
        push!(list, v)
    end
    write(out, serialize(list)); write(out, '\n')
end

main()

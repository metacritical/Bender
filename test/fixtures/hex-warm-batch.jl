# AI-authored driver for stock hex format/parser.
@noinline function round_trip(values::Vector{UInt32})
    total = UInt64(0)
    for (i,n) in enumerate(values)
        s = string(n, base=16)
        m = parse(UInt32, s, base=16)
        @assert m == n
        total += UInt64(i)*m + UInt64(ncodeunits(s))
    end
    total
end
values = parse.(UInt32, readlines(only(ARGS)))
warm = round_trip(values)
measured = round_trip(values)
@assert warm == measured
println(length(values), " ", measured)

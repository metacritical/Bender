# AI-authored matched reduction (not the vendored full pi benchmark).
# Volatile read of the runtime upper bound forces real work on each call.
const stop_cell = Ref(parse(Int,ARGS[1]))
@inline function observed_stop()
    GC.@preserve stop_cell Base.llvmcall("""
      %p = inttoptr i64 %0 to ptr
      %n = load volatile i64, ptr %p, align 8
      ret i64 %n
    """, Int, Tuple{Ptr{Int}}, Base.unsafe_convert(Ptr{Int},stop_cell))
end
Base.@noinline function ordered(n::Int)
    s = 0.0
    for i in 1:n-1
        s += 1.0 / (i*i)
    end
    s
end
function run(calls,expected)
    first = ordered(observed_stop())
    reinterpret(UInt64,first)==expected || error("warm-up differs")
    start=time_ns()
    for _ in 2:calls
        reinterpret(UInt64,ordered(observed_stop()))==expected || error("answer differs")
    end
    println("kernel_ms ",(time_ns()-start)/1e6/(calls-1))
    println("bits ",string(reinterpret(UInt64,first); base=16))
end
run(parse(Int,ARGS[2]),parse(UInt64,ARGS[3];base=16))

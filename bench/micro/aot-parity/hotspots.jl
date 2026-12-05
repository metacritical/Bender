# AI-authored sampling driver. Replace only the vendored timing macro; all
# calls, inputs and returned objects are those of the Julia benchmark.
using Profile
out, source = ARGS
Profile.init(n=2_000_000, delay=0.001)

function repeat_call(f, duration)
    start = time_ns()
    calls = 0
    while time_ns() - start < duration
        # Prevent constant folding/lifting across repeated diagnostic calls.
        Base.donotdelete(Base.inferencebarrier(f)())
        calls += 1
    end
    calls
end

function hotrow(f, name)
    repeat_call(f, 10_000_000)
    GC.gc()
    Profile.clear()
    Profile.@profile repeat_call(f, 1_500_000_000)
    open(joinpath(out, "$name.flat"), "w") do io
        Profile.print(IOContext(io, :displaysize => (10000, 400));
                      format=:flat, sortedby=:overhead, C=true, threads=1)
    end
end

text = read(source, String)
a = first(findfirst("macro timeit", text))
b = first(findfirst("## recursive fib ##", text))
driver = raw"""
macro timeit(ex, name)
    :(hotrow(() -> $(esc(ex)), $(esc(name))))
end
"""
include_string(Main, text[1:prevind(text, a)] * driver * text[b:end], source)

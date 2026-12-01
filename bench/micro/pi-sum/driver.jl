
# AI-authored measurement driver appended to the vendored kernel.
if haskey(ENV, "PI_PROFILE")
    using Profile, InteractiveUtils
    @eval function profile_kernel(warm)
        println("ready"); flush(stdout)
        Profile.clear()
        @profile for _ in 1:500
            result = Base.@noinline pisum()
            @assert result == warm
        end
        open(ENV["PI_OUTPUT"] * ".sample", "w") do io
            Profile.print(io; format=:flat, sortedby=:count)
            code_native(io, pisum, Tuple{})
        end
        println("profile-ok")
    end
end

function main()
    warm = Base.@noinline pisum()
    @assert warm == 1.6448340718480652
    if haskey(ENV, "PI_PROFILE")
        profile_kernel(warm)
    else
        for _ in 1:7
            t = time_ns()
            result = Base.@noinline pisum()
            ms = (time_ns() - t) / 1e6
            @printf("pi %.17g %.9f\n", result, ms)
        end
    end
end
main()

# AI-authored driver appended to the untouched vendored Julia fib definition.
function fib_driver(n::Int, mode, args)
    @assert n == 20
    if mode == "once"
        @assert isempty(args)
        result = fib(n)
        @assert result == 6765
        println("result,", result)
    else
        @assert mode == "warm" && length(args) == 2
        warmups, samples = parse.(Int, args)
        for _ in 1:warmups
            @assert fib(n) == 6765
        end
        for _ in 1:samples
            start = time_ns()
            result = fib(n)
            ns = time_ns() - start
            @assert result == 6765
            println("sample,", ns, ",", result)
        end
    end
end

fib_driver(parse(Int, ARGS[1]), ARGS[2], ARGS[3:end])

# AI-authored timing driver. Warm once in-process, then time the checked run.
using Printf
include(ENV["BENCH_JULIA_SOURCE"])
arg = get(ENV, "BENCH_ARGUMENT", "")
input = get(ENV, "BENCH_INPUT", "/dev/null")
function run_game(arg)
    isempty(arg) ? game_main() : game_main(parse(Int,arg))
end
open(input,"r") do io
    redirect_stdin(io) do
        redirect_stdout(devnull) do
            run_game(arg)
        end
    end
end
open(input,"r") do io
    redirect_stdin(io) do
        start = time_ns()
        run_game(arg)
        flush(stdout)
        @printf(stderr,"kernel_s=%.9f\n",(time_ns()-start)/1e9)
    end
end

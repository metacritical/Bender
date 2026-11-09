# bench/cross-runtime/wave-thread.rb
#
# Trampoline wave over THREADS: build a chain of N Ruby Threads, each blocked
# on its own Thread::SizedQueue(1) mailbox. Thread i pops a value, adds 1 and
# pushes it into thread i+1's queue. The sink queue yields the final value,
# which MUST equal N.
#
# A dependency chain, not parallel work: every hop waits for the previous one,
# and all threads share the main Ractor's GVL anyway. It measures thread
# creation plus per-hop queue handoff and GVL/thread wake-up latency.
#
# Why Threads: Thread + Thread::Queue is the everyday stdlib way to write a
# worker with a mailbox in Ruby. Ruby threads in the main Ractor are native
# threads by default (1:1), and macOS caps a process at 4096 threads, so this
# variant is run at SMALL N only; larger N is expected to fail with
# ThreadError, which the runner records. It is a reference point for how
# much the Fiber (wave.rb) and Ractor (wave-ractor.rb) arms save or cost.
# Stdlib only, no gems.
#
# Mapping to wave.ben:
#   proc/spawn (fn [] (proc/send down (+ 1 (proc/recv))))
#     -> Thread.new { down.push(up.pop + 1) }
#   proc/send head 0 / ev/take done -> head.push(0) / sink.pop
# Phases split the same way: spawn = Thread.new returning for every actor;
# wave = pushing 0 until the sink queue yields the result.
#
# Run:  ruby bench/cross-runtime/wave-thread.rb <n>
# Same output shape as wave.ben: `procs=N result=N` on stdout, timings on
# stderr.

n = Integer(ARGV[0], exception: false)
if n.nil? || n < 1
  warn "usage: wave-thread.rb <n>"
  exit 2
end

clock = -> { Process.clock_gettime(Process::CLOCK_MONOTONIC) }

# --- spawn: chain thread i -> thread i+1, sink queue at the end --------------
t0 = clock.call
sink = Thread::SizedQueue.new(1)
head = sink
threads = []
n.times do
  down = head
  up = Thread::SizedQueue.new(1)
  threads << Thread.new { down.push(up.pop + 1) }
  head = up
end
t1 = clock.call

# --- wave: push one value through the whole chain ----------------------------
head.push(0)
result = sink.pop
t2 = clock.call

raise "wave result must equal thread count" unless result == n
puts "procs=#{n} result=#{result}"
warn format("procs=%d result=%d spawn_ms=%.0f wave_ms=%.0f total_ms=%.0f",
            n, result, 1000 * (t1 - t0), 1000 * (t2 - t1), 1000 * (t2 - t0))
threads.each(&:join)

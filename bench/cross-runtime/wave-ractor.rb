# bench/cross-runtime/wave-ractor.rb
#
# Trampoline wave over RACTORS: build a chain of N Ractors. Ractor i takes a
# value from its own mailbox (Ractor.receive), adds 1 and sends it to Ractor
# i+1. The sink forwards the final value to the main Ractor's port; it MUST
# equal N.
#
# A dependency chain, not parallel work: every hop waits for the previous one,
# so it measures Ractor creation cost plus per-hop cross-Ractor message
# latency. Ractors CAN run in parallel (each has its own GVL), but a serial
# token gives them nothing to parallelise; this arm prices Ruby's only
# shared-nothing, mailbox-per-actor primitive -- the closest semantic match to
# a Bender proc or an Erlang process.
#
# Why Ractor: it is the stdlib actor (isolated heap, own mailbox, Ractor.send /
# Ractor.receive), Ruby 4.0 API (Ractor::Port; Ractor.yield/take are gone).
# It is heavyweight -- each Ractor carries its own VM state and is scheduled
# on native threads -- so large N may exhaust memory or time out. The runner
# records that as a failure rather than crashing; stdlib only, no gems.
#
# Mapping to wave.ben:
#   proc/spawn (fn [] (proc/send down (+ 1 (proc/recv))))
#     -> Ractor.new(down) { |d| d.send(Ractor.receive + 1) }
#   ev/thread-chan done / ev/take done -> Ractor::Port / port.receive
# Phases split the same way: spawn = Ractor.new returning for every actor;
# wave = sending 0 to the head until the main port receives the result.
#
# Run:  ruby bench/cross-runtime/wave-ractor.rb <n>
# Ruby prints a one-time "Ractor is experimental" warning on stderr. Output
# otherwise matches wave.ben: `procs=N result=N` on stdout, timings on stderr.

n = Integer(ARGV[0], exception: false)
if n.nil? || n < 1
  warn "usage: wave-ractor.rb <n>"
  exit 2
end

clock = -> { Process.clock_gettime(Process::CLOCK_MONOTONIC) }
done = Ractor::Port.new

# --- spawn: chain ractor i -> ractor i+1, sink at the end --------------------
t0 = clock.call
sink = Ractor.new(done) { |port| port.send(Ractor.receive) }
head = sink
n.times do
  head = Ractor.new(head) { |down| down.send(Ractor.receive + 1) }
end
t1 = clock.call

# --- wave: push one value through the whole chain ----------------------------
head.send(0)
result = done.receive
t2 = clock.call

raise "wave result must equal ractor count" unless result == n
puts "procs=#{n} result=#{result}"
warn format("procs=%d result=%d spawn_ms=%.0f wave_ms=%.0f total_ms=%.0f",
            n, result, 1000 * (t1 - t0), 1000 * (t2 - t1), 1000 * (t2 - t0))

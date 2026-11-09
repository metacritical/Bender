# bench/cross-runtime/wave.rb
#
# Trampoline wave over FIBER actors: build a chain of N Fibers, each owning a
# one-slot mailbox. Actor i receives a value, adds 1 and sends it to actor
# i+1. The sink reports the final value, which MUST equal N.
#
# A dependency chain, not parallel work: every hop waits for the previous one,
# so it measures spawn cost plus per-hop handoff and scheduling, never
# parallel speedup.
#
# Why Fibers with manual resume: a Fiber is Ruby's lightweight, stackful
# coroutine, and stdlib ships no Fiber::Scheduler implementation (that is the
# `async` gem). So this file carries a ~20-line run-queue scheduler: `send`
# fills the target's mailbox slot and enqueues it; the loop resumes runnable
# fibers in FIFO order; `receive` parks with Fiber.yield until the slot is
# full. All actors share ONE thread: concurrent, not parallel. Threads are in
# wave-thread.rb (small N only) and real parallel actors in wave-ractor.rb.
# Stdlib only, no gems.
#
# Mapping to wave.ben:
#   proc/spawn (fn [] (proc/send down (+ 1 (proc/recv))))
#     -> spawn { down.send(receive + 1) }
#   proc/send head 0 / ev/take done -> head.send(0); run; read sink result
# Phases split the same way: spawn = creating every actor and mailbox; wave =
# injecting 0 until the sink has the result.
#
# Lazy start (the default, and what the comparison measures): a spawned Fiber
# is not resumed until its first message arrives. Ruby gives a Fiber its stack
# on first resume and returns it to the fiber pool when the body finishes, so
# in this one-shot chain only a couple of stacks are live at any moment. That
# is a real advantage over runtimes whose actors run to their receive and park
# (Erlang, Go, Bender procs), and it is disclosed as such. The faithful
# "parked with a live stack" form is WAVE_RB_EAGER=1: it resumes each actor to
# its first receive during spawn. Measured ~30 KB of RSS per parked Fiber
# (100K actors: 2.7-3.2 GiB peak RSS), i.e. ~30 GB at 1M, which is not
# feasible on the 16 GB benchmark machine; it is run at small N only.
#
# Run:  ruby bench/cross-runtime/wave.rb <n>
# Emits the same line shape as wave.ben: deterministic `procs=N result=N` on
# stdout, phase timings on stderr.

class Scheduler
  def initialize
    @runq = []
  end

  def ready(actor)
    @runq.push(actor)
  end

  def run
    while (a = @runq.shift)
      a.fiber.resume
    end
  end
end

class Actor
  attr_reader :fiber, :result

  def initialize(sched, eager, &body)
    @sched = sched
    @slot = nil
    @fiber = Fiber.new { body.call(self) }
    @fiber.resume if eager # run to the first receive: park with a live stack
  end

  # One-slot mailbox: a second send before a receive is a protocol error.
  def send_msg(v)
    raise "mailbox full" unless @slot.nil?
    @slot = v
    @sched.ready(self)
  end

  def receive
    Fiber.yield while @slot.nil?
    v = @slot
    @slot = nil
    v
  end

  def finish(v)
    @result = v
  end
end

n = Integer(ARGV[0], exception: false)
if n.nil? || n < 1
  warn "usage: wave.rb <n>"
  exit 2
end

clock = -> { Process.clock_gettime(Process::CLOCK_MONOTONIC) }
sched = Scheduler.new
eager = ENV["WAVE_RB_EAGER"] == "1"

# --- spawn: chain actor i -> actor i+1, sink at the end ----------------------
t0 = clock.call
sink = Actor.new(sched, eager) { |me| me.finish(me.receive) }
head = sink
n.times do
  down = head
  head = Actor.new(sched, eager) { |me| down.send_msg(me.receive + 1) }
end
t1 = clock.call

# --- wave: push one value through the whole chain ----------------------------
head.send_msg(0)
sched.run
result = sink.result
t2 = clock.call

raise "wave result must equal actor count" unless result == n
puts "procs=#{n} result=#{result}"
warn format("procs=%d result=%d spawn_ms=%.0f wave_ms=%.0f total_ms=%.0f",
            n, result, 1000 * (t1 - t0), 1000 * (t2 - t1), 1000 * (t2 - t0))

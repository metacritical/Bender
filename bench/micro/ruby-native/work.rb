# AI-authored port, shared by CRuby, CRuby + YJIT, and Natalie.
def prime_odd?(number)
  divisor = 3
  while divisor * divisor <= number
    return false if number % divisor == 0
    divisor += 2
  end
  true
end

def count_shard(id, workers)
  count = 0
  candidate = 3 + 2 * id
  while candidate < 2_000_000
    count += 1 if prime_odd?(candidate)
    candidate += 2 * workers
  end
  count
end

def fib(n)
  n < 2 ? n : fib(n - 1) + fib(n - 2)
end

workload, workers_text = ARGV
workers = Integer(workers_text)
raise "workers must divide 24" unless workers.positive? && (24 % workers).zero?
raise "unknown workload" unless workload == "primes" || workload == "fib"

handles = Array.new(workers) do |id|
  Thread.new do
    if workload == "primes"
      count_shard(id, workers)
    else
      total = 0
      (24 / workers).times { total += fib(30) }
      total
    end
  end
end
puts handles.map(&:value).sum(workload == "primes" ? 1 : 0)

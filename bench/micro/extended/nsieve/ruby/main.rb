# AI-authored sieve of Eratosthenes port.
def sieve(n)
  flags = Array.new(n, true)
  count, i = 0, 2
  while i < n
    if flags[i]
      count += 1
      j = i * 2
      while j < n
        flags[j] = false
        j += i
      end
    end
    i += 1
  end
  printf "Primes up to %8d %8d\n", n, count
end

exponent = Integer(ARGV.fetch(0, "4"))
3.times { |i| sieve(10000 << (exponent - i)) }

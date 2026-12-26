# AI-authored coroutine chain: one Fiber per emitted prime.
def filter(source, prime)
  Fiber.new do
    loop do
      number = source.resume
      Fiber.yield(number) if number % prime != 0
    end
  end
end

source = Fiber.new do
  number = 2
  loop do
    Fiber.yield(number)
    number += 1
  end
end
Integer(ARGV.fetch(0, "100")).times do
  prime = source.resume
  puts prime
  source = filter(source, prime)
end

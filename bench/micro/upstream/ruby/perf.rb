# AI-authored port of the eight JuliaLang microbenchmarks. A process selects
# one row; it checks one warmup and every timed result before emitting CSV.

def fib(n)
  n < 2 ? n : fib(n - 1) + fib(n - 2)
end

def parse_integers
  rng = Random.new(1776)
  1000.times do
    value = rng.rand(1 << 32)
    raise "hex round trip" unless Integer(value.to_s(16), 16) == value
  end
  1000
end

def mandel(cr, ci)
  zr, zi = cr, ci
  count = 0
  while count < 80 && zr * zr + zi * zi <= 4.0
    zr, zi = zr * zr - zi * zi + cr, 2.0 * zr * zi + ci
    count += 1
  end
  count
end

def mandelperf
  total = 0
  (-10..10).each do |i|
    (-20..5).each { |j| total += mandel(j / 10.0, i / 10.0) }
  end
  total
end

def qsort(a, lo, hi)
  i, j = lo, hi
  while i < hi
    pivot = a[(lo + hi) / 2]
    while i <= j
      i += 1 while a[i] < pivot
      j -= 1 while a[j] > pivot
      if i <= j
        a[i], a[j] = a[j], a[i]
        i += 1
        j -= 1
      end
    end
    qsort(a, lo, j) if lo < j
    lo, j = i, hi
  end
  a
end

def sortperf
  rng = Random.new(1776)
  values = Array.new(5000) { rng.rand }
  qsort(values, 0, values.length - 1)
end

def pisum
  sum = 0.0
  500.times do
    sum = 0.0
    k = 1
    while k <= 10000
      sum += 1.0 / (k * k)
      k += 1
    end
  end
  sum
end

def multiply(a, b)
  height, inner, width = a.length, b.length, b[0].length
  c = Array.new(height) { Array.new(width, 0.0) }
  i = 0
  while i < height
    row = c[i]
    k = 0
    while k < inner
      value, other = a[i][k], b[k]
      j = 0
      while j < width
        row[j] += value * other[j]
        j += 1
      end
      k += 1
    end
    i += 1
  end
  c
end

def trace4(matrix)
  gram = multiply(matrix.transpose, matrix)
  square = multiply(gram, gram)
  fourth = multiply(square, square)
  sum = 0.0
  fourth.length.times { |i| sum += fourth[i][i] }
  sum
end

def normal_matrix(rng)
  Array.new(5) do
    Array.new(5) { Math.sqrt(-2.0 * Math.log(1.0 - rng.rand)) * Math.cos(2.0 * Math::PI * rng.rand) }
  end
end

def relative_stddev(values)
  mean = values.sum / values.length
  variance = values.map { |value| (value - mean) ** 2 }.sum / (values.length - 1)
  Math.sqrt(variance) / mean
end

def matrix_statistics
  rng = Random.new(1776)
  v, w = [], []
  1000.times do
    a, b, c, d = Array.new(4) { normal_matrix(rng) }
    p = Array.new(5) { |i| a[i] + b[i] + c[i] + d[i] }
    q = Array.new(5) { |i| a[i] + b[i] } + Array.new(5) { |i| c[i] + d[i] }
    v << trace4(p)
    w << trace4(q)
  end
  [relative_stddev(v), relative_stddev(w)]
end

def matrix_multiply
  rng = Random.new(1776)
  a = Array.new(1000000) { rng.rand }.pack("d*")
  b = Array.new(1000000) { rng.rand }.pack("d*")
  dgemm(a, b)
end

if RUBY_ENGINE == "natalie"
  require "ffi"
  def dgemm(a, b)
    unless defined?(@blas)
      @blas = Module.new
      @blas.extend(FFI::Library)
      @blas.ffi_lib(ENV.fetch("BENCH_OPENBLAS"))
      @blas.attach_function(:cblas_dgemm,
        [:int, :int, :int, :int, :int, :int, :double, :pointer, :int, :pointer, :int, :double, :pointer, :int],
        :void)
    end
    x, y, output = Array.new(3) { FFI::MemoryPointer.new(:double, 1000000) }
    x.write_string(a, a.bytesize)
    y.write_string(b, b.bytesize)
    @blas.cblas_dgemm(101, 111, 111, 1000, 1000, 1000, 1.0, x, 1000, y, 1000, 0.0, output, 1000)
    output.read_string(8).unpack1("d")
  end
else
  require "fiddle"
  def dgemm(a, b)
    unless defined?(@blas)
      @blas = Fiddle.dlopen(ENV.fetch("BENCH_OPENBLAS"))
      i, d, p = Fiddle::TYPE_INT, Fiddle::TYPE_DOUBLE, Fiddle::TYPE_VOIDP
      @gemm = Fiddle::Function.new(@blas["cblas_dgemm"],
        [i, i, i, i, i, i, d, p, i, p, i, d, p, i], Fiddle::TYPE_VOID)
    end
    output = Fiddle::Pointer.malloc(8000000, Fiddle::RUBY_FREE)
    @gemm.call(101, 111, 111, 1000, 1000, 1000, 1.0, a, 1000, b, 1000, 0.0, output, 1000)
    output[0, 8].unpack1("d")
  end
end

def print_to_file
  File.open("micro-output.txt", "w") do |file|
    1.upto(100000) { |i| file.printf("%d %d\n", i, i + 1) }
  end
end

def benchmark(row)
  case row
  when "recursion_fibonacci" then fib(20)
  when "parse_integers" then parse_integers
  when "userfunc_mandelbrot" then mandelperf
  when "recursion_quicksort" then sortperf
  when "iteration_pi_sum" then pisum
  when "matrix_statistics" then matrix_statistics
  when "matrix_multiply" then matrix_multiply
  when "print_to_file" then print_to_file
  else raise "unknown benchmark #{row}"
  end
end

def verify(row, value)
  ok = case row
  when "recursion_fibonacci" then value == 6765
  when "parse_integers" then value == 1000
  when "userfunc_mandelbrot" then value == 14791
  when "recursion_quicksort"
    rng = Random.new(1776)
    value == Array.new(5000) { rng.rand }.sort
  when "iteration_pi_sum" then (value - 1.6448340718480652).abs < 1e-12
  when "matrix_statistics" then value.all? { |x| x > 0.1 && x < 1.0 }
  when "matrix_multiply" then value > 200.0 && value < 300.0
  when "print_to_file"
    File.read("micro-output.txt") == (1..100000).map { |i| "#{i} #{i + 1}\n" }.join
  end
  raise "output check failed for #{row}: #{value}" unless ok
end

row = ARGV.fetch(0)
verify(row, benchmark(row))
best = Float::INFINITY
Integer(ARGV.fetch(1)).times do
  start = Process.clock_gettime(Process::CLOCK_MONOTONIC)
  result = benchmark(row)
  elapsed = Process.clock_gettime(Process::CLOCK_MONOTONIC) - start
  verify(row, result)
  best = elapsed if elapsed < best
end
printf "ruby,%s,%.6f\n", row, best * 1000.0

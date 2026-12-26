# AI-authored port of Stalin benchmarks/integ.sc.
function integrate_1d(lower, upper, f)
    d = (upper - lower) / 8.0
    return (f(lower) * 0.5 + f(lower + d) + f(lower + 2.0 * d) + f(lower + 3.0 * d) +
            f(lower + 4.0 * d) + f(upper - 3.0 * d) + f(upper - 2.0 * d) + f(upper - d) +
            f(upper) * 0.5) * d
end

function integrate_2d(x0, x1, y0, y1, f)
    integrate_1d(y0, y1, y -> integrate_1d(x0, x1, x -> f(x, y)))
end

function numeric_total(n)
    total = 0.0
    for i in 1:n
        total += integrate_2d(0.0, i * 1.0, 0.0, i * 2.0, (x, y) -> x * y)
    end
    total
end

function analytical_total(n)
    total = 0.0
    for i in 1:n
        square = (i * i) * 1.0
        total += square * square
    end
    total
end

function summed_error(n)
    total = 0.0
    for i in 1:n
        error = numeric_total(i) - analytical_total(i)
        total += error * error
    end
    total
end

println(summed_error(1000))

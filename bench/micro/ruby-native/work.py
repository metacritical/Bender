"""AI-authored Python port of the Ruby compiler blog worker workloads."""
import sys
from threading import Thread


def odd_prime(number):
    divisor = 3
    while divisor * divisor <= number:
        if number % divisor == 0:
            return False
        divisor += 2
    return True


def fib(n):
    return n if n < 2 else fib(n - 1) + fib(n - 2)


def main():
    kind, count = sys.argv[1:]
    workers = int(count)
    if kind not in ('primes', 'fib') or workers < 1 or 24 % workers:
        raise ValueError('expected a workload and a positive divisor of 24')
    totals = [None] * workers

    def worker(index):
        if kind == 'primes':
            totals[index] = sum(odd_prime(n) for n in range(3 + 2 * index, 2_000_000, 2 * workers))
        else:
            totals[index] = sum(fib(30) for _ in range(24 // workers))

    handles = [Thread(target=worker, args=(index,)) for index in range(workers)]
    for handle in handles:
        handle.start()
    for handle in handles:
        handle.join()
    print(sum(totals) + (kind == 'primes'))


if __name__ == '__main__':
    main()

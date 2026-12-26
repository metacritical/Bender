// AI-authored Go port of the Ruby compiler blog worker workloads.
package main

import (
	"fmt"
	"os"
	"runtime"
	"strconv"
)

func oddPrime(n int) bool {
	for divisor := 3; divisor*divisor <= n; divisor += 2 {
		if n%divisor == 0 {
			return false
		}
	}
	return true
}

func fib(n int) int {
	if n < 2 {
		return n
	}
	return fib(n-1) + fib(n-2)
}

func runWorker(primes bool, id, workers int, totals chan<- int) {
	total := 0
	if primes {
		for n := 3 + 2*id; n < 2000000; n += 2 * workers {
			if oddPrime(n) {
				total++
			}
		}
	} else {
		for i := 0; i < 24/workers; i++ {
			total += fib(30)
		}
	}
	totals <- total
}

func main() {
	workers, err := strconv.Atoi(os.Args[2])
	if err != nil || workers <= 0 || 24%workers != 0 {
		panic("invalid worker count")
	}
	primes := os.Args[1] == "primes"
	if !primes && os.Args[1] != "fib" {
		panic("expected primes or fib")
	}
	runtime.GOMAXPROCS(workers)
	totals := make(chan int, workers)
	for id := 0; id < workers; id++ {
		go runWorker(primes, id, workers, totals)
	}
	result := 0
	if primes {
		result = 1
	}
	for i := 0; i < workers; i++ {
		result += <-totals
	}
	fmt.Println(result)
}

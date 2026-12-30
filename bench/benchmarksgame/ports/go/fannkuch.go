package main

import (
	"fmt"
	"os"
	"strconv"
)

func main() {
	n := 7
	if len(os.Args) > 1 {
		if v, err := strconv.Atoi(os.Args[1]); err == nil {
			n = v
		}
	}
	if n < 1 {
		os.Exit(1)
	}
	p := make([]int, n)
	c := make([]int, n)
	q := make([]int, n)
	for i := 0; i < n; i++ {
		p[i] = i
	}
	r, sign, max, checksum := n, 1, 0, 0
	run := true
	for run {
		for r != 1 {
			c[r-1] = r
			r--
		}
		copy(q, p)
		flips := 0
		k := q[0]
		for k != 0 {
			for i, j := 0, k; i < j; i, j = i+1, j-1 {
				q[i], q[j] = q[j], q[i]
			}
			flips++
			k = q[0]
		}
		if flips > max {
			max = flips
		}
		checksum += sign * flips
		gen := false
		for !gen && run {
			if r == n {
				gen = true
				run = false
			} else {
				t := p[0]
				for i := 0; i < r; i++ {
					p[i] = p[i+1]
				}
				p[r] = t
				c[r]--
				if c[r] > 0 {
					gen = true
				} else {
					r++
				}
			}
		}
		sign = -sign
	}
	fmt.Printf("%d\nPfannkuchen(%d) = %d\n", checksum, n, max)
}

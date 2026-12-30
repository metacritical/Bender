package main

import (
	"fmt"
	"os"
	"strconv"
)

type Node struct {
	l, r *Node
}

func tree(d int) *Node {
	if d == 0 {
		return &Node{}
	}
	return &Node{tree(d - 1), tree(d - 1)}
}

func check(n *Node) int {
	if n.l == nil {
		return 1
	}
	return 1 + check(n.l) + check(n.r)
}

func main() {
	n := 10
	if len(os.Args) > 1 {
		if v, err := strconv.Atoi(os.Args[1]); err == nil {
			n = v
		}
	}
	m := n
	if m < 4 {
		m = 4
	}
	p := tree(m + 1)
	fmt.Printf("stretch tree of depth %d\t check: %d\n", m+1, check(p))
	longl := tree(m)
	for d := 4; d <= m; d += 2 {
		it := 1 << (m - d + 4)
		sum := 0
		for i := 0; i < it; i++ {
			sum += check(tree(d))
		}
		fmt.Printf("%d\t trees of depth %d\t check: %d\n", it, d, sum)
	}
	fmt.Printf("long lived tree of depth %d\t check: %d\n", m, check(longl))
}

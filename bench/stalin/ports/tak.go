// AI-authored Go port of the public-domain Stalin tak.sc.
package main

import "fmt"

func tak(x, y, z int) int {
	if y < x {
		return tak(tak(x-1, y, z), tak(y-1, z, x), tak(z-1, x, y))
	}
	return z
}

func main() {
	for i := 0; i < 1000; i++ {
		fmt.Println(tak(18, 12, 6))
	}
}

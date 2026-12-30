package main

import (
	"bufio"
	"fmt"
	"os"
	"strconv"
)

func main() {
	n := 200
	if len(os.Args) > 1 {
		if v, err := strconv.Atoi(os.Args[1]); err == nil {
			n = v
		}
	}
	w := bufio.NewWriterSize(os.Stdout, 65536)
	fmt.Fprintf(w, "P4\n%d %d\n", n, n)
	fn := float64(n)
	for y := 0; y < n; y++ {
		ci := 2.0*float64(y)/fn - 1.0
		b := byte(0)
		bits := 0
		for x := 0; x < n; x++ {
			cr := 2.0*float64(x)/fn - 1.5
			zr, zi := 0.0, 0.0
			i := 0
			for ; i < 50; i++ {
				zr2 := zr * zr
				zi2 := zi * zi
				zi = 2.0*(zr*zi) + ci
				zr = zr2 - zi2 + cr
				if zr*zr+zi*zi > 4.0 {
					break
				}
			}
			b = b << 1
			if i == 50 {
				b |= 1
			}
			bits++
			if bits == 8 {
				_ = w.WriteByte(b)
				b = 0
				bits = 0
			}
		}
		if bits > 0 {
			_ = w.WriteByte(b << (8 - bits))
		}
	}
	_ = w.Flush()
}

// AI-authored (agent-generated) Go translation of opensimplex/c/opensimplex.c, itself an AI-authored
// implementation of Kurt Spencer's public-domain OpenSimplex noise algorithm
// (https://gist.github.com/KdotJPG/b1270127455a94ac5d19).  Written fresh from that C file; no third-party
// source is copied.   Usage: app PASSES
package main

import (
	"fmt"
	"math"
	"os"
	"strconv"
)

const (
	stretch = -0.211324865405187
	squish  = 0.366025403784439
	norm    = 47.0
)

var grad = [16]int{5, 2, 2, 5, -5, 2, -2, 5, 5, -2, 2, -5, -5, -2, -2, -5}
var perm [256]int

func seedPerm(seed int64) {
	var src [256]int
	for i := range src {
		src[i] = i
	}
	s := uint64(seed)
	for k := 0; k < 3; k++ {
		s = s*6364136223846793005 + 1442695040888963407
	}
	for i := 255; i >= 0; i-- {
		s = s*6364136223846793005 + 1442695040888963407
		r := int((int64(s) + 31) % int64(i+1)) // truncating, like C
		if r < 0 {
			r += i + 1
		}
		perm[i] = src[r]
		src[r] = src[i]
	}
}

func contrib(xi, yi int, dx, dy float64) float64 {
	a := 2.0 - dx*dx - dy*dy
	if a <= 0 {
		return 0.0
	}
	g := perm[(perm[xi&255]+yi)&255] & 14
	a *= a
	return a * a * (float64(grad[g])*dx + float64(grad[g+1])*dy)
}

func noise2(x, y float64) float64 {
	so := (x + y) * stretch
	xs, ys := x+so, y+so
	xb, yb := int(math.Floor(xs)), int(math.Floor(ys))
	sq := float64(xb+yb) * squish
	dx0, dy0 := x-(float64(xb)+sq), y-(float64(yb)+sq)
	fx, fy := xs-float64(xb), ys-float64(yb)
	sum := fx + fy
	v := 0.0
	v += contrib(xb+1, yb, dx0-1-squish, dy0-0-squish)
	v += contrib(xb, yb+1, dx0-0-squish, dy0-1-squish)
	var ex, ey int
	var edx, edy float64
	if sum <= 1 {
		z := 1 - sum
		if z > fx || z > fy {
			if fx > fy {
				ex, ey, edx, edy = xb+1, yb-1, dx0-1, dy0+1
			} else {
				ex, ey, edx, edy = xb-1, yb+1, dx0+1, dy0-1
			}
		} else {
			ex, ey = xb+1, yb+1
			edx, edy = dx0-1-2*squish, dy0-1-2*squish
		}
	} else {
		z := 2 - sum
		if z < fx || z < fy {
			if fx > fy {
				ex, ey, edx, edy = xb+2, yb, dx0-2-2*squish, dy0-2*squish
			} else {
				ex, ey, edx, edy = xb, yb+2, dx0-2*squish, dy0-2-2*squish
			}
		} else {
			ex, ey, edx, edy = xb, yb, dx0, dy0
		}
		xb++
		yb++
		dx0 = dx0 - 1 - 2*squish
		dy0 = dy0 - 1 - 2*squish
	}
	v += contrib(xb, yb, dx0, dy0)
	v += contrib(ex, ey, edx, edy)
	return v / norm
}

func main() {
	passes := 1
	if len(os.Args) > 1 {
		passes, _ = strconv.Atoi(os.Args[1])
	}
	total := 0.0
	for p := 0; p < passes; p++ {
		seedPerm(int64(p))
		for y := 0; y < 1024; y++ {
			for x := 0; x < 1024; x++ {
				total += noise2(float64(x)/64.0, float64(y)/64.0)
			}
		}
	}
	fmt.Printf("%.6f\n", total)
}

package main

import (
	"fmt"
	"math"
	"os"
	"strconv"
)

const (
	pi = 3.141592653589793
	sm = 4.0 * pi * pi
	d  = 365.24
)

var (
	x  = [5]float64{0, 4.8414314424647209, 8.34336671824457987, 12.894369562139131, 15.3796971148509165}
	y  = [5]float64{0, -1.16032004402742839, 4.12479856412430479, -15.1111514016986312, -25.9193146099879641}
	z  = [5]float64{0, -.103622044471123109, -.403523417114321381, -.223307578892655734, .179258772950371181}
	vx = [5]float64{0, 1.66007664274403694e-3 * d, -2.76742510726862411e-3 * d, 2.96460137564761618e-3 * d, 2.68067772490389322e-3 * d}
	vy = [5]float64{0, 7.69901118419740425e-3 * d, 4.99852801234917238e-3 * d, 2.37847173959480950e-3 * d, 1.62824170038242295e-3 * d}
	vz = [5]float64{0, -6.90460016972063023e-5 * d, 2.30417297573763929e-5 * d, -2.96589568540237556e-5 * d, -9.51592254519715870e-5 * d}
	m  = [5]float64{sm, 9.54791938424326609e-4 * sm, 2.85885980666130812e-4 * sm, 4.36624404335156298e-5 * sm, 5.15138902046611451e-5 * sm}
)

func energy() float64 {
	e := 0.0
	for i := 0; i < 5; i++ {
		e += .5 * m[i] * (vx[i]*vx[i] + vy[i]*vy[i] + vz[i]*vz[i])
		for j := i + 1; j < 5; j++ {
			dx := x[i] - x[j]
			dy := y[i] - y[j]
			dz := z[i] - z[j]
			e -= m[i] * m[j] / math.Sqrt(dx*dx+dy*dy+dz*dz)
		}
	}
	return e
}

func main() {
	n := 1000
	if len(os.Args) > 1 {
		if v, err := strconv.Atoi(os.Args[1]); err == nil {
			n = v
		}
	}
	px, py, pz := 0.0, 0.0, 0.0
	for i := 0; i < 5; i++ {
		px += vx[i] * m[i]
		py += vy[i] * m[i]
		pz += vz[i] * m[i]
	}
	vx[0] = -px / sm
	vy[0] = -py / sm
	vz[0] = -pz / sm
	fmt.Printf("%.9f\n", energy())
	for k := 0; k < n; k++ {
		for i := 0; i < 5; i++ {
			for j := i + 1; j < 5; j++ {
				dx := x[i] - x[j]
				dy := y[i] - y[j]
				dz := z[i] - z[j]
				ds := dx*dx + dy*dy + dz*dz
				mag := .01 / (ds * math.Sqrt(ds))
				vx[i] -= dx * m[j] * mag
				vy[i] -= dy * m[j] * mag
				vz[i] -= dz * m[j] * mag
				vx[j] += dx * m[i] * mag
				vy[j] += dy * m[i] * mag
				vz[j] += dz * m[i] * mag
			}
		}
		for i := 0; i < 5; i++ {
			x[i] += .01 * vx[i]
			y[i] += .01 * vy[i]
			z[i] += .01 * vz[i]
		}
	}
	fmt.Printf("%.9f\n", energy())
}

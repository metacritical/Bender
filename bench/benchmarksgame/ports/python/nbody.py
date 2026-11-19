# AI-authored (agent-generated) Python port of bench/benchmarksgame/nbody.ben.
# Same SoA layout, update order and floating-point grouping as the reference.
# Usage: python3 nbody.py N
import math
import sys

PI = 3.141592653589793
SOLAR_MASS = 4.0 * PI * PI
DAYS_PER_YEAR = 365.24
NB = 5
DT = 0.01

INIT_DATA = [
    [0.0, 0.0, 0.0,
     0.0, 0.0, 0.0,
     SOLAR_MASS],
    [4.8414314424647209, -1.16032004402742839, -0.103622044471123109,
     1.66007664274403694e-3 * DAYS_PER_YEAR,
     7.69901118419740425e-3 * DAYS_PER_YEAR,
     -6.90460016972063023e-5 * DAYS_PER_YEAR,
     9.54791938424326609e-4 * SOLAR_MASS],
    [8.34336671824457987, 4.12479856412430479, -0.403523417114321381,
     -2.76742510726862411e-3 * DAYS_PER_YEAR,
     4.99852801234917238e-3 * DAYS_PER_YEAR,
     2.30417297573763929e-5 * DAYS_PER_YEAR,
     2.85885980666130812e-4 * SOLAR_MASS],
    [12.894369562139131, -15.1111514016986312, -0.223307578892655734,
     2.96460137564761618e-3 * DAYS_PER_YEAR,
     2.37847173959480950e-3 * DAYS_PER_YEAR,
     -2.96589568540237556e-5 * DAYS_PER_YEAR,
     4.36624404335156298e-5 * SOLAR_MASS],
    [15.3796971148509165, -25.9193146099879641, 0.179258772950371181,
     2.68067772490389322e-3 * DAYS_PER_YEAR,
     1.62824170038242295e-3 * DAYS_PER_YEAR,
     -9.51592254519715870e-5 * DAYS_PER_YEAR,
     5.15138902046611451e-5 * SOLAR_MASS],
]


def make_vec(k):
    return [INIT_DATA[i][k] for i in range(NB)]


def offset_momentum(vxs, vys, vzs, ms):
    px = 0.0
    py = 0.0
    pz = 0.0
    for i in range(5):
        px += vxs[i] * ms[i]
        py += vys[i] * ms[i]
        pz += vzs[i] * ms[i]
    vxs[0] = -(px / SOLAR_MASS)
    vys[0] = -(py / SOLAR_MASS)
    vzs[0] = -(pz / SOLAR_MASS)
    return vxs


def advance(dt, xs, ys, zs, vxs, vys, vzs, ms):
    for i in range(5):
        for j in range(i + 1, 5):
            dx = xs[i] - xs[j]
            dy = ys[i] - ys[j]
            dz = zs[i] - zs[j]
            dsq = dx * dx + dy * dy + dz * dz
            mag = dt / (dsq * math.sqrt(dsq))
            vxs[i] = vxs[i] - dx * ms[j] * mag
            vys[i] = vys[i] - dy * ms[j] * mag
            vzs[i] = vzs[i] - dz * ms[j] * mag
            vxs[j] = vxs[j] + dx * ms[i] * mag
            vys[j] = vys[j] + dy * ms[i] * mag
            vzs[j] = vzs[j] + dz * ms[i] * mag
    for i in range(5):
        xs[i] = xs[i] + dt * vxs[i]
        ys[i] = ys[i] + dt * vys[i]
        zs[i] = zs[i] + dt * vzs[i]
    return xs


def energy(xs, ys, zs, vxs, vys, vzs, ms):
    e = 0.0
    for i in range(5):
        e += 0.5 * ms[i] * (vxs[i] * vxs[i] + vys[i] * vys[i] + vzs[i] * vzs[i])
        for j in range(i + 1, 5):
            dx = xs[i] - xs[j]
            dy = ys[i] - ys[j]
            dz = zs[i] - zs[j]
            e -= (ms[i] * ms[j]) / math.sqrt(dx * dx + dy * dy + dz * dz)
    return e


def main():
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 1000
    xs = make_vec(0)
    ys = make_vec(1)
    zs = make_vec(2)
    vxs = make_vec(3)
    vys = make_vec(4)
    vzs = make_vec(5)
    ms = make_vec(6)
    offset_momentum(vxs, vys, vzs, ms)
    print("%.9f" % energy(xs, ys, zs, vxs, vys, vzs, ms))
    for _ in range(n):
        advance(DT, xs, ys, zs, vxs, vys, vzs, ms)
    print("%.9f" % energy(xs, ys, zs, vxs, vys, vzs, ms))


if __name__ == "__main__":
    main()

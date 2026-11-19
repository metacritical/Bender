// AI-authored (agent-generated) single-threaded port of the Benchmarks Game program; same algorithm and FP operation order as bench/benchmarksgame/nbody.ben.
// Runs unmodified on node, bun and deno.
const argv = typeof Deno !== "undefined" ? Deno.args : process.argv.slice(2);
function writeBytes(u8) {
  if (typeof Deno !== "undefined") {
    let o = 0;
    while (o < u8.length) o += Deno.stdout.writeSync(u8.subarray(o));
  } else {
    process.stdout.write(u8);
  }
}
function writeText(s) { writeBytes(new TextEncoder().encode(s)); }
// Plain port: ordinary JS arrays of doubles (the .ben uses plain arrays too).
const PI = 3.141592653589793;
const SOLAR_MASS = 4.0 * PI * PI;
const DAYS = 365.24;
const DT = 0.01;
const NB = 5;
const init = [
  [0.0, 0.0, 0.0, 0.0, 0.0, 0.0, SOLAR_MASS],
  [4.8414314424647209, -1.16032004402742839, -0.103622044471123109,
   1.66007664274403694e-3 * DAYS, 7.69901118419740425e-3 * DAYS, -6.90460016972063023e-5 * DAYS,
   9.54791938424326609e-4 * SOLAR_MASS],
  [8.34336671824457987, 4.12479856412430479, -0.403523417114321381,
   -2.76742510726862411e-3 * DAYS, 4.99852801234917238e-3 * DAYS, 2.30417297573763929e-5 * DAYS,
   2.85885980666130812e-4 * SOLAR_MASS],
  [12.894369562139131, -15.1111514016986312, -0.223307578892655734,
   2.96460137564761618e-3 * DAYS, 2.37847173959480950e-3 * DAYS, -2.96589568540237556e-5 * DAYS,
   4.36624404335156298e-5 * SOLAR_MASS],
  [15.3796971148509165, -25.9193146099879641, 0.179258772950371181,
   2.68067772490389322e-3 * DAYS, 1.62824170038242295e-3 * DAYS, -9.51592254519715870e-5 * DAYS,
   5.15138902046611451e-5 * SOLAR_MASS],
];
const mk = (k) => { const a = new Array(NB).fill(0.0); for (let i = 0; i < NB; i++) a[i] = init[i][k]; return a; };
const xs = mk(0), ys = mk(1), zs = mk(2), vxs = mk(3), vys = mk(4), vzs = mk(5), ms = mk(6);
function offsetMomentum() {
  let px = 0.0, py = 0.0, pz = 0.0;
  for (let i = 0; i < 5; i++) {
    px += vxs[i] * ms[i];
    py += vys[i] * ms[i];
    pz += vzs[i] * ms[i];
  }
  vxs[0] = -(px / SOLAR_MASS);
  vys[0] = -(py / SOLAR_MASS);
  vzs[0] = -(pz / SOLAR_MASS);
}
function advance(dt) {
  for (let i = 0; i < 5; i++) {
    for (let j = i + 1; j < 5; j++) {
      const dx = xs[i] - xs[j];
      const dy = ys[i] - ys[j];
      const dz = zs[i] - zs[j];
      const dsq = dx * dx + dy * dy + dz * dz;
      const mag = dt / (dsq * Math.sqrt(dsq));
      vxs[i] = vxs[i] - dx * ms[j] * mag;
      vys[i] = vys[i] - dy * ms[j] * mag;
      vzs[i] = vzs[i] - dz * ms[j] * mag;
      vxs[j] = vxs[j] + dx * ms[i] * mag;
      vys[j] = vys[j] + dy * ms[i] * mag;
      vzs[j] = vzs[j] + dz * ms[i] * mag;
    }
  }
  for (let i = 0; i < 5; i++) {
    xs[i] = xs[i] + dt * vxs[i];
    ys[i] = ys[i] + dt * vys[i];
    zs[i] = zs[i] + dt * vzs[i];
  }
}
function energy() {
  let e = 0.0;
  for (let i = 0; i < 5; i++) {
    e += 0.5 * ms[i] * (vxs[i] * vxs[i] + vys[i] * vys[i] + vzs[i] * vzs[i]);
    for (let j = i + 1; j < 5; j++) {
      const dx = xs[i] - xs[j];
      const dy = ys[i] - ys[j];
      const dz = zs[i] - zs[j];
      e -= (ms[i] * ms[j]) / Math.sqrt(dx * dx + dy * dy + dz * dz);
    }
  }
  return e;
}
const n = parseInt(argv[0] ?? "1000", 10);
offsetMomentum();
let s = energy().toFixed(9) + "\n";
for (let step = 0; step < n; step++) advance(DT);
s += energy().toFixed(9) + "\n";
writeText(s);

// AI-authored (agent-generated) single-threaded port of the Benchmarks Game program; same algorithm and FP operation order as bench/benchmarksgame/spectralnorm.ben.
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
function A(i, j) {
  const t = i + j;
  return 1.0 / ((t * (t + 1)) / 2 + i + 1);
}
function Au(n, v, w) {
  for (let i = 0; i < n; i++) {
    let s = 0.0;
    for (let j = 0; j < n; j++) s += A(i, j) * v[j];
    w[i] = s;
  }
}
function Atu(n, v, w) {
  for (let i = 0; i < n; i++) {
    let s = 0.0;
    for (let j = 0; j < n; j++) s += A(j, i) * v[j];
    w[i] = s;
  }
}
function AtAu(n, v, w, tmp) { Au(n, v, tmp); Atu(n, tmp, w); }
const n = parseInt(argv[0] ?? "100", 10);
const u = new Array(n).fill(1.0), v = new Array(n).fill(0.0), tmp = new Array(n).fill(0.0);
for (let i = 0; i < 10; i++) { AtAu(n, u, v, tmp); AtAu(n, v, u, tmp); }
let vBv = 0.0, vv = 0.0;
for (let i = 0; i < n; i++) { vBv += u[i] * v[i]; vv += v[i] * v[i]; }
writeText(Math.sqrt(vBv / vv).toFixed(9) + "\n");

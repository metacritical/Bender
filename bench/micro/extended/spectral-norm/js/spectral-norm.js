// AI-authored translation (agent-generated), single-threaded, of the spectral-norm
// program bench/algorithm/spectral-norm/8.py / 1.lua (Programming-Language-
// Benchmarks; originally the Computer Language Benchmarks Game algorithm):
// power method on the infinite matrix A, 10 iterations of AtA.
// (The upstream JS entry 6.js uses worker_threads, so it was not used.)
// Usage: node spectral-norm.js N
function A(i, j) {
  const ij = i + j;
  return 1.0 / ((ij * (ij + 1)) / 2 + i + 1);
}
function Au(n, u, v) {
  for (let i = 0; i < n; i++) {
    let s = 0.0;
    for (let j = 0; j < n; j++) s += A(i, j) * u[j];
    v[i] = s;
  }
}
function Atu(n, u, v) {
  for (let i = 0; i < n; i++) {
    let s = 0.0;
    for (let j = 0; j < n; j++) s += A(j, i) * u[j];
    v[i] = s;
  }
}
function AtAu(n, u, v, w) { Au(n, u, w); Atu(n, w, v); }

const n = process.argv.length > 2 ? parseInt(process.argv[2]) : 100;
const u = new Float64Array(n).fill(1.0), v = new Float64Array(n), w = new Float64Array(n);
for (let i = 0; i < 10; i++) { AtAu(n, u, v, w); AtAu(n, v, u, w); }
let vBv = 0.0, vv = 0.0;
for (let i = 0; i < n; i++) { vBv += u[i] * v[i]; vv += v[i] * v[i]; }
console.log(Math.sqrt(vBv / vv).toFixed(9));

// AI-authored translation (agent-generated) of bench/algorithm/nsieve/1.py /
// 1.c (Programming-Language-Benchmarks): sieve of Eratosthenes over
// 10000<<n, 10000<<(n-1), 10000<<(n-2) one-byte flags.  Usage: node nsieve.js N
function nsieve(m) {
  const flags = new Uint8Array(m).fill(1);
  let count = 0;
  for (let i = 2; i < m; i++) {
    if (flags[i]) {
      count++;
      for (let j = i << 1; j < m; j += i) flags[j] = 0;
    }
  }
  console.log(`Primes up to ${String(m).padStart(8)} ${String(count).padStart(8)}`);
}
const n = process.argv.length > 2 ? parseInt(process.argv[2]) : 4;
for (let i = 0; i < 3; i++) nsieve(10000 << (n - i));

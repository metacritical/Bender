// AI-authored translation (agent-generated) of the single-threaded
// fannkuch-redux algorithm (count-down rotation driver; same as
// bench/algorithm/fannkuch-redux/1.rs of Programming-Language-Benchmarks).
// Usage: node fannkuch-redux.js N
function fannkuch(n) {
  const perm1 = new Int32Array(n), count = new Int32Array(n), perm = new Int32Array(n);
  for (let i = 0; i < n; i++) perm1[i] = i;
  let maxflips = 0, checksum = 0, permcount = 0, r = n;
  for (;;) {
    while (r !== 1) { count[r - 1] = r; r--; }
    perm.set(perm1);
    let flips = 0, k;
    while ((k = perm[0]) !== 0) {
      for (let i = 0, j = k; i < j; i++, j--) { const t = perm[i]; perm[i] = perm[j]; perm[j] = t; }
      flips++;
    }
    if (flips > maxflips) maxflips = flips;
    checksum += permcount % 2 === 0 ? flips : -flips;
    for (;;) {
      if (r === n) return [checksum, maxflips];
      const p0 = perm1[0];
      for (let i = 0; i < r; i++) perm1[i] = perm1[i + 1];
      perm1[r] = p0;
      if (--count[r] > 0) break;
      r++;
    }
    permcount++;
  }
}
const n = process.argv.length > 2 ? parseInt(process.argv[2]) : 7;
const [c, m] = fannkuch(n);
console.log(`${c}\nPfannkuchen(${n}) = ${m}`);

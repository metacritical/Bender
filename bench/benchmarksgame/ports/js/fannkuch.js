// AI-authored (agent-generated) single-threaded port of the Benchmarks Game program; same algorithm and FP operation order as bench/benchmarksgame/fannkuch.ben.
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
function countFlips(q, perm) {
  const n = q.length;
  for (let i = 0; i < n; i++) q[i] = perm[i];
  let flips = 0;
  let k = q[0];
  while (k !== 0) {
    let i = 0, j = k;
    while (i < j) { const t = q[i]; q[i] = q[j]; q[j] = t; i++; j--; }
    flips++;
    k = q[0];
  }
  return flips;
}
function core(perm1, count, q, n, out) {
  for (let i = 0; i < n; i++) perm1[i] = i;
  let maxflips = 0, sign = 1, checksum = 0, r = n, running = true;
  while (running) {
    while (r !== 1) { count[r - 1] = r; r--; }
    const flips = countFlips(q, perm1);
    if (flips > maxflips) maxflips = flips;
    checksum += sign * flips;
    let gen = false;
    while (!gen && running) {
      if (r === n) { out[0] = maxflips; gen = true; running = false; }
      else {
        const p0 = perm1[0];
        let i = 0;
        while (i < r) { perm1[i] = perm1[i + 1]; i++; }
        perm1[r] = p0;
        count[r] = count[r] - 1;
        if (count[r] > 0) gen = true; else r++;
      }
    }
    sign = -sign;
  }
  return checksum;
}
const n = parseInt(argv[0] ?? "7", 10);
const z = () => new Array(n).fill(0);
const out = [0];
const checksum = core(z(), z(), z(), n, out);
writeText(checksum + "\nPfannkuchen(" + n + ") = " + out[0] + "\n");

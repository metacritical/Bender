// AI-authored (agent-generated) single-threaded port of the Benchmarks Game program; same algorithm and FP operation order as bench/benchmarksgame/mandelbrot.ben.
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
const MAX_ITER = 50;
function mandelIter(cr, ci) {
  let zi = 0.0, zr = 0.0, i = 0;
  while (i < MAX_ITER) {
    const zr2 = zr * zr;
    const zi2 = zi * zi;
    zi = 2.0 * (zr * zi) + ci;
    zr = (zr2 - zi2) + cr;
    if (zr * zr + zi * zi > 4.0) break;
    i++;
  }
  return i;
}
const n = parseInt(argv[0] ?? "200", 10);
const hdr = new TextEncoder().encode("P4\n" + n + " " + n + "\n");
const out = new Uint8Array(hdr.length + n * Math.ceil(n / 8));
out.set(hdr, 0);
let pos = hdr.length;
for (let y = 0; y < n; y++) {
  const ci = (2.0 * y) / n - 1.0;
  let byte = 0, bits = 0;
  for (let x = 0; x < n; x++) {
    const cr = (2.0 * x) / n - 1.5;
    byte = byte << 1;
    if (mandelIter(cr, ci) === MAX_ITER) byte = byte | 1;
    bits++;
    if (bits === 8) { out[pos++] = byte; byte = 0; bits = 0; }
  }
  if (bits > 0) out[pos++] = (byte << (8 - bits)) & 255;
}
writeBytes(out.subarray(0, pos));

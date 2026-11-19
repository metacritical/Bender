// AI-authored (agent-generated) single-threaded port of the Benchmarks Game program; same algorithm and FP operation order as bench/benchmarksgame/binary-trees.ben.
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
function bottomUpTree(depth) {
  if (depth === 0) return [null, null];
  const node = [null, null];
  node[0] = bottomUpTree(depth - 1);
  node[1] = bottomUpTree(depth - 1);
  return node;
}
function itemCheck(t) {
  return t[0] ? 1 + itemCheck(t[0]) + itemCheck(t[1]) : 1;
}
const n = parseInt(argv[0] ?? "10", 10);
const minDepth = 4;
const maxDepth = minDepth > n ? minDepth : n;
const stretchDepth = maxDepth + 1;
let s = "";
let stretch = bottomUpTree(stretchDepth);
s += "stretch tree of depth " + stretchDepth + "\t check: " + itemCheck(stretch) + "\n";
stretch = null;
const longLived = bottomUpTree(maxDepth);
for (let d = minDepth; d <= maxDepth; d += 2) {
  const iterations = 1 << (maxDepth - d + minDepth);
  let check = 0;
  for (let i = 0; i < iterations; i++) check = check + itemCheck(bottomUpTree(d));
  s += iterations + "\t trees of depth " + d + "\t check: " + check + "\n";
}
s += "long lived tree of depth " + maxDepth + "\t check: " + itemCheck(longLived) + "\n";
writeText(s);

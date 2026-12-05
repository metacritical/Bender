// AI-authored (agent-generated) JavaScript translation of opensimplex/c/opensimplex.c, itself an
// AI-authored implementation of Kurt Spencer's public-domain OpenSimplex noise algorithm
// (https://gist.github.com/KdotJPG/b1270127455a94ac5d19).  Written fresh from that C file; no
// third-party source is copied.  Usage: node opensimplex.js PASSES
'use strict';
const STRETCH = -0.211324865405187, SQUISH = 0.366025403784439, NORM = 47.0;
const GRAD = new Int32Array([5, 2, 2, 5, -5, 2, -2, 5, 5, -2, 2, -5, -5, -2, -2, -5]);
const perm = new Int32Array(256);

function seedPerm(seed) {            // 64-bit LCG with BigInt (only ~770 steps per pass)
  const src = new Int32Array(256);
  for (let i = 0; i < 256; i++) src[i] = i;
  let s = BigInt.asUintN(64, BigInt(seed));
  const MUL = 6364136223846793005n, INC = 1442695040888963407n;
  for (let k = 0; k < 3; k++) s = BigInt.asUintN(64, s * MUL + INC);
  for (let i = 255; i >= 0; i--) {
    s = BigInt.asUintN(64, s * MUL + INC);
    let r = Number((BigInt.asIntN(64, s) + 31n) % BigInt(i + 1));   // BigInt % truncates like C
    if (r < 0) r += i + 1;
    perm[i] = src[r];
    src[r] = src[i];
  }
}

function contrib(xi, yi, dx, dy) {
  let a = 2.0 - dx * dx - dy * dy;
  if (a <= 0) return 0.0;
  const g = perm[(perm[xi & 255] + yi) & 255] & 14;
  a *= a;
  return a * a * (GRAD[g] * dx + GRAD[g + 1] * dy);
}

function noise2(x, y) {
  const so = (x + y) * STRETCH;
  const xs = x + so, ys = y + so;
  let xb = Math.floor(xs), yb = Math.floor(ys);
  const sq = (xb + yb) * SQUISH;
  let dx0 = x - (xb + sq), dy0 = y - (yb + sq);
  const fx = xs - xb, fy = ys - yb, sum = fx + fy;
  let v = 0;
  v += contrib(xb + 1, yb, dx0 - 1 - SQUISH, dy0 - 0 - SQUISH);
  v += contrib(xb, yb + 1, dx0 - 0 - SQUISH, dy0 - 1 - SQUISH);
  let ex, ey, edx, edy;
  if (sum <= 1) {
    const z = 1 - sum;
    if (z > fx || z > fy) {
      if (fx > fy) { ex = xb + 1; ey = yb - 1; edx = dx0 - 1; edy = dy0 + 1; }
      else { ex = xb - 1; ey = yb + 1; edx = dx0 + 1; edy = dy0 - 1; }
    } else {
      ex = xb + 1; ey = yb + 1;
      edx = dx0 - 1 - 2 * SQUISH; edy = dy0 - 1 - 2 * SQUISH;
    }
  } else {
    const z = 2 - sum;
    if (z < fx || z < fy) {
      if (fx > fy) { ex = xb + 2; ey = yb; edx = dx0 - 2 - 2 * SQUISH; edy = dy0 - 2 * SQUISH; }
      else { ex = xb; ey = yb + 2; edx = dx0 - 2 * SQUISH; edy = dy0 - 2 - 2 * SQUISH; }
    } else {
      ex = xb; ey = yb; edx = dx0; edy = dy0;
    }
    xb += 1; yb += 1;
    dx0 = dx0 - 1 - 2 * SQUISH;
    dy0 = dy0 - 1 - 2 * SQUISH;
  }
  v += contrib(xb, yb, dx0, dy0);
  v += contrib(ex, ey, edx, edy);
  return v / NORM;
}

const passes = process.argv.length > 2 ? parseInt(process.argv[2], 10) : 1;
let total = 0.0;
for (let p = 0; p < passes; p++) {
  seedPerm(p);
  for (let y = 0; y < 1024; y++)
    for (let x = 0; x < 1024; x++)
      total += noise2(x / 64.0, y / 64.0);
}
console.log(total.toFixed(6));

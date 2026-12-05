// AI-authored (agent-generated) JavaScript implementation of the OpenSimplex 2D noise benchmark ( algorithm: OpenSimplex noise by Kurt Spencer, public domain
// https://gist.github.com/KdotJPG/b1270127455a94ac5d19).
// Usage: node opensimplex.js PASSES     -> prints sum, 6 decimals
const STRETCH = -0.211324865405187;
const SQUISH = 0.366025403784439;
const NORM = 47;
const GRAD = new Int32Array([5, 2, 2, 5, -5, 2, -2, 5, 5, -2, 2, -5, -5, -2, -2, -5]);

function makePerm(seed) {
  // 64-bit wrapping LCG: BigInt, only 259 steps per pass.
  const c1 = 0x5851F42D4C957F2Dn, c2 = 0x14057B7EF767814Fn;
  const perm = new Int32Array(256), source = new Int32Array(256);
  for (let i = 0; i < 256; i++) source[i] = i;
  let s = BigInt.asIntN(64, BigInt(seed));
  for (let k = 0; k < 3; k++) s = BigInt.asIntN(64, s * c1 + c2);
  for (let i = 255; i >= 0; i--) {
    s = BigInt.asIntN(64, s * c1 + c2);
    let r = Number(BigInt.asIntN(64, s + 31n) % BigInt(i + 1)); // BigInt % truncates like C
    if (r < 0) r += i + 1;
    perm[i] = source[r];
    source[r] = source[i];
  }
  return perm;
}

function fastFloor(x) { const xi = Math.trunc(x); return x < xi ? xi - 1 : xi; }

function evalNoise(perm, x, y) {
  const extrapolate = (xsb, ysb, dx, dy) => {
    const index = perm[(perm[xsb & 0xFF] + ysb) & 0xFF] & 0x0E;
    return GRAD[index] * dx + GRAD[index + 1] * dy;
  };
  const stretchOffset = (x + y) * STRETCH;
  const xs = x + stretchOffset, ys = y + stretchOffset;
  let xsb = fastFloor(xs), ysb = fastFloor(ys);
  const squishOffset = (xsb + ysb) * SQUISH;
  const xb = xsb + squishOffset, yb = ysb + squishOffset;
  const xins = xs - xsb, yins = ys - ysb;
  const inSum = xins + yins;
  let dx0 = x - xb, dy0 = y - yb;
  let dxExt, dyExt, xsvExt, ysvExt;
  let value = 0;
  const dx1 = dx0 - 1 - SQUISH, dy1 = dy0 - 0 - SQUISH;
  let attn1 = 2 - dx1 * dx1 - dy1 * dy1;
  if (attn1 > 0) { attn1 *= attn1; value += attn1 * attn1 * extrapolate(xsb + 1, ysb + 0, dx1, dy1); }
  const dx2 = dx0 - 0 - SQUISH, dy2 = dy0 - 1 - SQUISH;
  let attn2 = 2 - dx2 * dx2 - dy2 * dy2;
  if (attn2 > 0) { attn2 *= attn2; value += attn2 * attn2 * extrapolate(xsb + 0, ysb + 1, dx2, dy2); }
  if (inSum <= 1) {
    const zins = 1 - inSum;
    if (zins > xins || zins > yins) {
      if (xins > yins) { xsvExt = xsb + 1; ysvExt = ysb - 1; dxExt = dx0 - 1; dyExt = dy0 + 1; }
      else { xsvExt = xsb - 1; ysvExt = ysb + 1; dxExt = dx0 + 1; dyExt = dy0 - 1; }
    } else {
      xsvExt = xsb + 1; ysvExt = ysb + 1;
      dxExt = dx0 - 1 - 2 * SQUISH; dyExt = dy0 - 1 - 2 * SQUISH;
    }
  } else {
    const zins = 2 - inSum;
    if (zins < xins || zins < yins) {
      if (xins > yins) {
        xsvExt = xsb + 2; ysvExt = ysb + 0;
        dxExt = dx0 - 2 - 2 * SQUISH; dyExt = dy0 + 0 - 2 * SQUISH;
      } else {
        xsvExt = xsb + 0; ysvExt = ysb + 2;
        dxExt = dx0 + 0 - 2 * SQUISH; dyExt = dy0 - 2 - 2 * SQUISH;
      }
    } else { dxExt = dx0; dyExt = dy0; xsvExt = xsb; ysvExt = ysb; }
    xsb += 1; ysb += 1;
    dx0 = dx0 - 1 - 2 * SQUISH; dy0 = dy0 - 1 - 2 * SQUISH;
  }
  let attn0 = 2 - dx0 * dx0 - dy0 * dy0;
  if (attn0 > 0) { attn0 *= attn0; value += attn0 * attn0 * extrapolate(xsb, ysb, dx0, dy0); }
  let attnExt = 2 - dxExt * dxExt - dyExt * dyExt;
  if (attnExt > 0) { attnExt *= attnExt; value += attnExt * attnExt * extrapolate(xsvExt, ysvExt, dxExt, dyExt); }
  return value / NORM;
}

const passes = process.argv.length > 2 ? parseInt(process.argv[2]) : 1;
let result = 0;
for (let p = 0; p < passes; p++) {
  const perm = makePerm(p);
  for (let y = 0; y < 1024; y++) {
    const sy = y / 64;
    for (let x = 0; x < 1024; x++) result += evalNoise(perm, x / 64, sy);
  }
}
console.log(result.toFixed(6));

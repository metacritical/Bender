// AI-authored (agent-generated) Rust translation of opensimplex/c/opensimplex.c, itself an AI-authored
// implementation of Kurt Spencer's public-domain OpenSimplex noise algorithm
// (https://gist.github.com/KdotJPG/b1270127455a94ac5d19).  Written fresh from that C file; no third-party
// source is copied.   Usage: app PASSES
const STRETCH: f64 = -0.211324865405187;
const SQUISH: f64 = 0.366025403784439;
const NORM: f64 = 47.0;
const GRAD: [i32; 16] = [5, 2, 2, 5, -5, 2, -2, 5, 5, -2, 2, -5, -5, -2, -2, -5];

fn seed_perm(seed: i64) -> [i32; 256] {
    let mut perm = [0i32; 256];
    let mut src = [0i32; 256];
    for i in 0..256 {
        src[i] = i as i32;
    }
    let mut s = seed as u64;
    let step = |s: u64| s.wrapping_mul(6364136223846793005).wrapping_add(1442695040888963407);
    for _ in 0..3 {
        s = step(s);
    }
    for i in (0..256usize).rev() {
        s = step(s);
        let mut r = ((s as i64).wrapping_add(31) % (i as i64 + 1)) as i32; // truncating, like C
        if r < 0 {
            r += i as i32 + 1;
        }
        perm[i] = src[r as usize];
        src[r as usize] = src[i];
    }
    perm
}

#[inline(always)]
fn contrib(perm: &[i32; 256], xi: i32, yi: i32, dx: f64, dy: f64) -> f64 {
    let mut a = 2.0 - dx * dx - dy * dy;
    if a <= 0.0 {
        return 0.0;
    }
    let g = (perm[((perm[(xi & 255) as usize] + yi) & 255) as usize] & 14) as usize;
    a *= a;
    a * a * (GRAD[g] as f64 * dx + GRAD[g + 1] as f64 * dy)
}

fn noise2(perm: &[i32; 256], x: f64, y: f64) -> f64 {
    let so = (x + y) * STRETCH;
    let (xs, ys) = (x + so, y + so);
    let (mut xb, mut yb) = (xs.floor() as i32, ys.floor() as i32);
    let sq = (xb + yb) as f64 * SQUISH;
    let (mut dx0, mut dy0) = (x - (xb as f64 + sq), y - (yb as f64 + sq));
    let (fx, fy) = (xs - xb as f64, ys - yb as f64);
    let sum = fx + fy;
    let mut v = 0.0;
    v += contrib(perm, xb + 1, yb, dx0 - 1.0 - SQUISH, dy0 - 0.0 - SQUISH);
    v += contrib(perm, xb, yb + 1, dx0 - 0.0 - SQUISH, dy0 - 1.0 - SQUISH);
    let (ex, ey, edx, edy);
    if sum <= 1.0 {
        let z = 1.0 - sum;
        if z > fx || z > fy {
            if fx > fy {
                (ex, ey, edx, edy) = (xb + 1, yb - 1, dx0 - 1.0, dy0 + 1.0);
            } else {
                (ex, ey, edx, edy) = (xb - 1, yb + 1, dx0 + 1.0, dy0 - 1.0);
            }
        } else {
            (ex, ey) = (xb + 1, yb + 1);
            (edx, edy) = (dx0 - 1.0 - 2.0 * SQUISH, dy0 - 1.0 - 2.0 * SQUISH);
        }
    } else {
        let z = 2.0 - sum;
        if z < fx || z < fy {
            if fx > fy {
                (ex, ey, edx, edy) = (xb + 2, yb, dx0 - 2.0 - 2.0 * SQUISH, dy0 - 2.0 * SQUISH);
            } else {
                (ex, ey, edx, edy) = (xb, yb + 2, dx0 - 2.0 * SQUISH, dy0 - 2.0 - 2.0 * SQUISH);
            }
        } else {
            (ex, ey, edx, edy) = (xb, yb, dx0, dy0);
        }
        xb += 1;
        yb += 1;
        dx0 = dx0 - 1.0 - 2.0 * SQUISH;
        dy0 = dy0 - 1.0 - 2.0 * SQUISH;
    }
    v += contrib(perm, xb, yb, dx0, dy0);
    v += contrib(perm, ex, ey, edx, edy);
    v / NORM
}

fn main() {
    let passes: i64 = std::env::args().nth(1).and_then(|s| s.parse().ok()).unwrap_or(1);
    let mut total = 0.0f64;
    for p in 0..passes {
        let perm = seed_perm(p);
        for y in 0..1024 {
            for x in 0..1024 {
                total += noise2(&perm, x as f64 / 64.0, y as f64 / 64.0);
            }
        }
    }
    println!("{:.6}", total);
}

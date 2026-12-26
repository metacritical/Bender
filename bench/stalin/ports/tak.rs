// AI-authored Rust port of the public-domain Stalin tak.sc.
use std::hint::black_box;

fn tak(x: i32, y: i32, z: i32) -> i32 {
    if y < x {
        tak(tak(x - 1, y, z), tak(y - 1, z, x), tak(z - 1, x, y))
    } else {
        z
    }
}

fn main() {
    for _ in 0..1000 {
        println!("{}", tak(black_box(18), 12, 6));
    }
}

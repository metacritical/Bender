// AI-authored clock-only diagnostic; no benchmark work is measured.
use std::time::Instant;

fn main() {
    let mut previous = Instant::now();
    let mut minimum = u128::MAX;
    let mut positive = 0;
    for _ in 0..2048 {
        let now = Instant::now();
        let ticks = now.checked_duration_since(previous)
            .expect("Rust clock moved backward").as_nanos();
        previous = now;
        if ticks != 0 {
            minimum = minimum.min(ticks);
            positive += 1;
        }
    }
    assert!(positive > 0, "Rust clock produced no positive deltas");
    println!("hex-clock-v1 rust 2048 1000000000 {} {}", minimum, positive);
}

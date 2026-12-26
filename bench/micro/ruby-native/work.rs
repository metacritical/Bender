// AI-authored Rust port of the Ruby compiler blog worker workloads.
use std::{env, hint::black_box, thread};

fn prime(n: u32) -> bool {
    let mut divisor = 3;
    while divisor * divisor <= n {
        if n % divisor == 0 {
            return false;
        }
        divisor += 2;
    }
    true
}

fn fib(n: u32) -> u32 {
    if n < 2 { n } else { fib(n - 1) + fib(n - 2) }
}

fn main() {
    let args: Vec<_> = env::args().collect();
    let primes = match args[1].as_str() {
        "primes" => true,
        "fib" => false,
        _ => panic!("expected primes or fib"),
    };
    let workers: u32 = args[2].parse().expect("worker count");
    assert!(workers > 0 && 24 % workers == 0);
    let handles: Vec<_> = (0..workers)
        .map(|id| thread::spawn(move || {
            if primes {
                (3 + 2 * id..2_000_000).step_by((2 * workers) as usize)
                    .filter(|&n| prime(n)).count() as u32
            } else {
                (0..24 / workers).map(|_| fib(black_box(30))).sum()
            }
        }))
        .collect();
    let result: u32 = handles.into_iter().map(|handle| handle.join().expect("worker")).sum();
    println!("{}", result + u32::from(primes));
}

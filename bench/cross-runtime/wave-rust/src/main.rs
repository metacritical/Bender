//! AI-authored Tokio reference: one real task and a capacity-one channel per hop.
use std::time::Instant;
use tokio::{runtime::Builder, sync::mpsc};

fn main() {
    let n: usize = std::env::args()
        .nth(1)
        .expect("missing hop count")
        .parse()
        .unwrap();
    let rt = Builder::new_current_thread().build().unwrap();
    rt.block_on(async move {
        let t0 = Instant::now();
        let (mut head, mut sink) = mpsc::channel::<usize>(1);
        for _ in 0..n {
            let (tx, mut rx) = mpsc::channel(1);
            let down = head;
            head = tx;
            tokio::spawn(async move {
                let token = rx.recv().await.expect("hop closed");
                down.send(token + 1).await.expect("next hop closed");
            });
        }
        let t1 = Instant::now();
        head.send(0).await.expect("head closed");
        let result = sink.recv().await.expect("sink closed");
        let t2 = Instant::now();
        assert_eq!(result, n);
        println!(
            "procs={n} result={result} spawn_ms={} wave_ms={} total_ms={}",
            (t1 - t0).as_millis(),
            (t2 - t1).as_millis(),
            (t2 - t0).as_millis()
        );
    });
}

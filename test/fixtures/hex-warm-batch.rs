// AI-authored driver for stock hex format/parser.
fn main() {
    let contents=std::fs::read_to_string(std::env::args().nth(1).unwrap()).unwrap();
    let values:Vec<u32>=contents.lines().map(|s|s.parse().unwrap()).collect();
    let warm=round_trip(std::hint::black_box(&values));
    let measured=round_trip(std::hint::black_box(&values));
    assert_eq!(warm,measured);
    println!("{} {}",values.len(),measured);
}
#[inline(never)]
fn round_trip(values:&[u32]) -> u64 {
    let mut total=0u64;
    for (i,&n) in values.iter().enumerate() {
        let s = format!("{:x}", n);
        let m = u32::from_str_radix(&s, 16).unwrap();
        assert_eq!(m,n);
        total += (i as u64+1)*u64::from(m)+s.len() as u64;
    }
    total
}

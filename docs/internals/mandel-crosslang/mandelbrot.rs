// AI-authored scalar PBM translation under user direction.
use std::io::{self,Write};
fn main() {
 let n:usize=std::env::args().nth(1).unwrap().parse().unwrap(); assert!(n>0 && n%8==0);
 let row=n/8; let mut out=vec![0u8;row*n];
 for y in 0..n { let ci=(2.0*(y as f64))/(n as f64)-1.0; let mut byte:u8=0;let mut bits=0;let mut p=y*row;
  for x in 0..n { let cr=(2.0*(x as f64))/(n as f64)-1.5;let mut zi:f64=0.0;let mut zr:f64=0.0;let mut i=0;
   while i<50 {let zr2=zr*zr;let zi2=zi*zi;zi=2.0*(zr*zi)+ci;zr=(zr2-zi2)+cr;if zr*zr+zi*zi>4.0 {break} i+=1;}
   byte=(byte<<1)|((i==50) as u8);bits+=1;if bits==8 {out[p]=byte;p+=1;bits=0;byte=0;}
  }
 }
 let stdout=io::stdout();let mut f=io::BufWriter::new(stdout.lock());write!(f,"P4\n{} {}\n",n,n).unwrap();f.write_all(&out).unwrap();f.flush().unwrap();
}

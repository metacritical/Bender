// AI-authored; algorithm: binary-trees.ben. Deviation: Box nodes instead of Bender arrays.
struct Node(Option<Box<Node>>,Option<Box<Node>>);
fn tree(d:usize)->Box<Node>{if d==0{Box::new(Node(None,None))}else{Box::new(Node(Some(tree(d-1)),Some(tree(d-1))))}}
fn check(t:&Node)->usize{1+t.0.as_ref().map_or(0,|x|check(x))+t.1.as_ref().map_or(0,|x|check(x))}
fn main(){let n=std::env::args().nth(1).unwrap_or("10".into()).parse::<usize>().unwrap().max(4);let t=tree(n+1);println!("stretch tree of depth {}\t check: {}",n+1,check(&t));drop(t);let t=tree(n);for d in (4..=n).step_by(2){let it=1<<(n-d+4);let mut c=0;for _ in 0..it{c+=check(&tree(d));}println!("{}\t trees of depth {}\t check: {}",it,d,c);}println!("long lived tree of depth {}\t check: {}",n,check(&t));}

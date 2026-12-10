"""AI-authored, locked offline Rust trace adapter; no timing or dependency substitution."""
from hashlib import sha256
import os
from pathlib import Path
import shutil

from qualification_runtime import replace_once, run

SOURCE = Path(__file__).resolve().parent/'rust'
PINS = {
    '1.rs':'5e53eefb8658386b51050a003add302a02df49c86f8e47a37a084f30e090923c',
    'Cargo.toml':'a15b6d1024dcb197cb6aed41b914d915ed191526d0530a91a5673712d4f61e43',
    'Cargo.lock':'097780b434a439bd89ef4f57fe4df1c7313708c8312d841ab013496df19774dc',
}

WITNESS = '''fn trace_row(op: char, i: usize, seed: u32, key: u32, result: Option<u32>, lru: &LRU<u32, u32>) {
    let mut keys = Vec::new();
    let mut previous: Option<NodePtr<(u32,u32)>> = None;
    let mut next = lru.entries.head.clone();
    while let Some(node) = next {
        assert!(keys.len() < lru.size);
        let entry = node.borrow();
        let (key, value) = entry.data;
        assert_eq!(key, value);
        let mapped = lru.key_lookup.get(&key).unwrap().upgrade().unwrap();
        assert!(Rc::ptr_eq(&mapped, &node));
        match (&previous, &entry.prev) {
            (None, None) => (),
            (Some(p), Some(w)) => assert!(Rc::ptr_eq(p, &w.upgrade().unwrap())),
            _ => panic!("LRU predecessor mismatch"),
        }
        keys.push(key.to_string());
        next = entry.next.clone();
        drop(entry);
        previous = Some(node);
    }
    match (previous, &lru.entries.tail) {
        (None, None) => (),
        (Some(p), Some(w)) => assert!(Rc::ptr_eq(&p, &w.upgrade().unwrap())),
        _ => panic!("LRU tail mismatch"),
    }
    assert_eq!(keys.len(), lru.entries.len);
    assert_eq!(keys.len(), lru.key_lookup.len());
    let result = result.map(|v| v.to_string()).unwrap_or_else(|| "-".into());
    println!("{op} {i} {seed} {key} {result}|{}", keys.join(","));
}

'''


def instrument(text):
    edits = (
        ('pub fn put(&mut self, key: K, value: V) {',
         'pub fn put(&mut self, key: K, value: V) -> Option<K> {\n        let mut victim = None;'),
        ('                self.key_lookup.remove(&head.borrow().data.0);',
         '                victim = Some(head.borrow().data.0.clone());\n'
         '                self.key_lookup.remove(&head.borrow().data.0);\n'
         '                assert!(!self.key_lookup.contains_key(victim.as_ref().unwrap()));'),
        ('            self.key_lookup.insert(key, node);\n        }\n    }\n}',
         '            self.key_lookup.insert(key, node);\n        }\n        victim\n    }\n}'),
        ('fn main() {',WITNESS+'fn main() {'),
        ('    for _i in 0..n {','    for i in 0..n {'),
        ('        lru.put(n0, n0);',
         "        let victim = lru.put(n0, n0);\n        trace_row('P', i, rng0.seed, n0, victim, &lru);"),
        ('        if let Some(_) = lru.get(&n1) {',
         '        let value = lru.get(&n1);\n        if value.is_some() {'),
        ('            missed += 1;\n        }\n    }',
         "            missed += 1;\n        }\n        trace_row('G', i, rng1.seed, n1, value, &lru);\n    }"),
    )
    for old,new in edits:
        text = replace_once(text,old,new)
    return text


def commands(work, env):
    tool = env.get('CARGO','cargo')
    found = shutil.which(tool,path=env.get('PATH'))
    if not found:
        raise ValueError(f'requested LRU Rust trace requires Cargo ({tool})')
    rustc_tool = env.get('RUSTC','rustc')
    rustc = shutil.which(rustc_tool,path=env.get('PATH'))
    if not rustc:
        raise ValueError(f'requested LRU Rust trace requires rustc ({rustc_tool})')
    files = {name:(SOURCE/name).read_bytes() for name in PINS}
    if any(sha256(raw).hexdigest() != PINS[name] for name,raw in files.items()):
        raise ValueError('Rust LRU trace source or Cargo pin drift')
    child = dict(env)
    for key in ('MAKEFLAGS','MFLAGS','CARGO_MAKEFLAGS','RUSTFLAGS','CARGO_ENCODED_RUSTFLAGS',
                'RUSTC_WRAPPER','RUSTC_WORKSPACE_WRAPPER','CARGO_BUILD_TARGET'):
        child.pop(key,None)
    child['RUSTC'] = str(Path(rustc).absolute())
    child['CARGO_HOME'] = env.get('CARGO_HOME', str(Path.home()/'.cargo'))
    # Read from the pre-populated dependency cache without downloading or
    # replacing the pinned hashbrown dependency. All build outputs are local.
    commands = []
    for kind in ('stock','trace'):
        folder = work/kind
        folder.mkdir()
        for name,raw in files.items():
            if kind == 'trace' and name == '1.rs':
                raw = instrument(raw.decode('utf-8')).encode('utf-8')
            (folder/name).write_bytes(raw)
        app = folder/'target/release/app'
        result = run([Path(found).absolute(),'build','--release','--locked','--offline',
                      '--manifest-path',folder/'Cargo.toml','--target-dir',folder/'target'],
                     folder,child,timeout=240)
        if result.returncode or not app.is_file():
            raise ValueError(f'Rust LRU {kind}: locked offline build failed: {result.stderr[-1800:]!r}')
        if (folder/'Cargo.lock').read_bytes() != files['Cargo.lock']:
            raise ValueError('Rust LRU build changed its lockfile')
        commands.append([app])
    return tuple(commands)

#!/usr/bin/env python3
"""AI-authored read-only audit of machine-local frozen CLBG code evidence.

Checks listings and their links to the exactness arms, not execution, compiler
reproducibility, portable archives, dynamic attribution, or timing parity.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys


INDEX = '2e71e238b17f65c3c15391a6954b325c1aecc918bfeae59a3d9dc693a804337e'
ARMS = ('vm', 'plain', 'native', 'sbcl', 'sbcl-best')
# Relative to the machine-local artifact root, normally /private/tmp.
CASES = {
    'fannkuch': ('fannkuch-clbg12.FlNkzo', 'r62-codegen', '4a1a9ae0db3ef11b4539994f55519d0882005bc9f68638821d116178ba15369f', (3, 3)),
    'nbody': ('nbody-clbg50m.91eIwv', 'r63-codegen', '47a687e8bb719b887afa01054fd8fa95036840d4301994a571454c3f45c379df', (5, 5)),
    'binary-trees': ('binarytrees-clbg21.QlH20A', 'r64-codegen', '5d64fb2b72e5199efd3c346c9ed9f0c82f984451ea95401fc4405553a3f0489b', (3, 3)),
    'fasta': ('nbody-clbg50m.91eIwv/fasta25m', 'r66-codegen', 'bb93112020c6a27482a1265a11860f967ae29aa4c29072457f2503052313f51d', (6, 6)),
    'mandelbrot': ('mandelbrot-clbg16000.w5Ob7j', 'r67-codegen', 'bbd6433ea49551dfa46fc64c4b68bfca83997578e4388735081e65d606da2ada', (2, 2)),
    'revcomp': ('revcomp-clbg25m.aP20QV', 'r68-codegen', '6becf20ad9d3ff03a566c8e71bb96a0f34240af032cc76beb91119be9e8539f0', (3, 2)),
    'k-nucleotide': ('knucleotide-clbg25m.C1obxK', 'r69-codegen', '3bc8e4c6803cb6e91de84b8f2b99759e7c0e0bde577f321296cc4b115e9f7765', (6, 8)),
    'regex-redux': ('regexredux-clbg5m.RwGpnP', 'r70-codegen', 'a088d080ed5264380461b97424ec9e7c429be21581fce54b3fa8ef33b6968074', (8, 11)),
}
SPECTRAL_FILES = {
    'sbcl.asm': '4ea146dc357bc2c7ee6a4d3f478d77804231f655e3c016f9f136bc0bff42f6e3',
    'sbcl-best.asm': '592c971fab6282171b4fdfb94bf81836a97c5f8b7c07d5ce79bf595ac806bc93',
    'verified.json': '4dcb5c57efeda68b4c5269e6da527b5611309b6ea46464ad3aa49ad6630ee4e1',
    'disasm.txt': '7b3b6d2bd0412d64db6de9d69a520be105b2b20bf1b46b3dd59a45641125cca4',
    'native.c': 'a641bf2be843521f8fe7e1a8b9dafd07a2646890c224b931fa18ec9a8236906c',
    'native-native/native.c': '3ddca168b1c6976c4abbdb1852eff5ef7e00858553cfd274512d84437b84a95c',
    'native-native/native-executors.txt': 'cbc371697def32485ed7bc0795c105dded61e826bdc487f7165aad20d7aa91b9',
    'native-native/native-continuations.txt': 'e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855',
}


def need(ok, why):
    if not ok:
        raise ValueError(why)


def checked_digest(path, expected):
    with path.open('rb') as f:
        actual = hashlib.file_digest(f, 'sha256').hexdigest()
    need(actual == expected, f'hash mismatch: {path}')


def verify_images(case):
    paths = {}
    for a in ARMS:
        arm = case['arms'][a]
        r = arm['program']; p = Path(r['path'])
        need(arm['status'] == 'exact' and p.resolve(strict=True) == Path(r['resolved']) and
             p.stat().st_size == r['bytes'], f'canonical arm drift: {a}: {p}')
        checked_digest(p, r['sha256'])
        paths[str(p)] = r['sha256']
    return paths


def listing(path, count):
    names = re.findall(r'^; disassembly for ([^\r\n]+)', path.read_text(), re.M)
    need(len(names) == len(set(names)) == count and 'GAME-MAIN' in names,
         f'wrong function listing coverage: {path}')


def bytecode(path):
    defs = {}
    current = None
    for line in path.read_text().splitlines():
        fields = line.split('\t')
        if fields[0] == 'DEF':
            current = json.loads(fields[1]); need(current not in defs, f'duplicate def: {path}')
            defs[current] = 0
        elif fields[0] == 'INS':
            need(current in defs and int(fields[1]) == defs[current], f'broken word sequence: {path}')
            defs[current] += 1
    need(len(defs) >= 2 and all(defs.values()), f'missing bytecode definitions: {path}')
    return defs


def verify_case(root, name, spec, case, images):
    base, directory, digest, counts = spec
    folder = root/base/directory
    path = folder/'inventory.json'
    checked_digest(path, digest)
    data = json.loads(path.read_text())
    need(data['timing'] is False and data['target'] == case['workload'], f'target/scope drift: {name}')
    refs = data['files']
    # Fannkuch's older capture omitted the VM binary from its local inventory;
    # the canonical index separately pins that image and the benchmark source.
    vm = case['arms']['vm']['program']['path']
    for path, sha in images.items():
        if name == 'fannkuch' and path == vm and path not in refs:
            continue
        need(refs.get(path) == sha, f'canonical image not pinned by capture: {path}')
    required = [folder/'sbcl.txt', folder/'sbcl-best.txt', folder/'bender.disasm',
                folder/'native.nm', folder/'plain.nm', (root/base/'native-native/native.c')]
    if name == 'nbody':
        required[-1] = root/'nbody-parity-check.TvFLVn/nbody-native-native/native.c'
    need(all(str(path) in refs for path in required), f'missing code files: {name}')
    for path, sha in refs.items():
        checked_digest(Path(path), sha)
    listing(required[0], counts[0]); listing(required[1], counts[1])
    recorded = data.get('bender_words', data.get('bender_bytecode_words', data.get('bytecode_words')))
    need(bytecode(required[2]) == recorded, f'bytecode count drift: {name}')
    return len(refs)


def verify_spectral(root, case, images):
    folder = root/'spectralnorm-clbg5500.I2xroz'
    need(case['workload'] == 5500, 'Spectralnorm target drift')
    for key, sha in SPECTRAL_FILES.items():
        checked_digest(folder/key, sha)
    frozen = json.loads((folder/'verified.json').read_text())
    source_root = Path('/private/tmp/tvec-inline-qualify.c0pzFz/checkout/bench/benchmarksgame')
    for key, sha in frozen['sources'].items():
        checked_digest(source_root/key, sha)
    receipt = frozen['runs']['5500']
    checked_digest(Path(receipt['sbcl']['cmd'][0]), frozen['sbcl_exe'])
    for a in ARMS:
        r = receipt[a]
        p = r['env']['BENCH_FASL'] if a.startswith('sbcl') else r['cmd'][0]
        need(r['exact'] is True and images.get(p) == r['artifact_sha256'], f'Spectralnorm arm drift: {a}')
    listing(folder/'sbcl.asm', 5); listing(folder/'sbcl-best.asm', 5)
    need(sum(bytecode(folder/'disasm.txt').values()) == 124, 'Spectralnorm bytecode count drift')
    return len(SPECTRAL_FILES)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--root', type=Path, default=Path('/private/tmp'))
    opts = p.parse_args()
    try:
        path = opts.root/'clbg-exactness-index.RKbhH9/final-index.json'
        checked_digest(path, INDEX)
        cases = json.loads(path.read_text())['workloads']
        need(set(cases) == set(CASES)|{'spectralnorm'}, 'workload set drift')
        for n, spec in CASES.items():
            count = verify_case(opts.root, n, spec, cases[n], verify_images(cases[n]))
            print(f'{n}: five canonical image identities; {count} supporting file references')
        n = 'spectralnorm'
        count = verify_spectral(opts.root, cases[n], verify_images(cases[n]))
        print(f'{n}: five canonical image identities; {count} supporting file references')
    except (OSError, ValueError, KeyError, TypeError, IndexError) as e:
        print(f'code evidence rejected: {e}', file=sys.stderr)
        return 1
    print('Nine static inventories verified; not a timing or attribution result.')
    return 0


if __name__ == '__main__':
    sys.exit(main())

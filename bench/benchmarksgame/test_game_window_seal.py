#!/usr/bin/env python3
"""AI-authored sealed-window replay; the real writer runs with synthetic I/O."""
from contextlib import contextmanager
import json
import os
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from unittest.mock import patch

from game_receipt_audit import H, J
from game_window_seal import LOCAL, PAYLOAD, QUALIFICATION, read_window
from test_game_receipts import check, no_child, reject, replay


def write(path, obj):
    path.write_text(json.dumps(obj,allow_nan=False)+'\n')


@contextmanager
def restore(*paths):
    originals = {p:p.read_bytes() for p in paths}
    try:
        yield
    finally:
        for p, raw in originals.items():
            p.write_bytes(raw)


def prepared_fixture(folder, **options):
    folder.mkdir(exist_ok=True)
    root, receipts = folder/'packet', folder/'receipts'
    receipts.mkdir()
    packet = receipts/'run-synthetic'
    packet.mkdir()
    baseline,commands,oracles = replay(root,'retry',inputs=True,**options)
    prep = root/'preparation.json'
    write(prep,{'scope':'synthetic only'})
    intent = {'root':str(root),'scope':'synthetic only',
              'root_before':{'preparation.json':H(prep)}}
    write(packet/'intent.json',intent)
    write(packet/'started.json',{'pid':1234,'state':'spawned, not qualified'})
    (packet/'runner.stdout').write_text('synthetic writer output\n')
    (packet/'runner.stderr').write_bytes(b'')
    end = packet/'exit.json'

    def seal(**changes):
        hashes = {k:H(root/k) for k in PAYLOAD}
        hashes.update({k:H(packet/k) for k in LOCAL})
        write(end,{'outcome':'returned; receipts unqualified','returncode':0,
                   'child_disposition':'reaped','file_hashes_after':hashes,
                   'root_spent':True,'postpins_verified':True,'qualification':QUALIFICATION,**changes})

    seal()

    def read():
        return read_window(packet,receipts,intent,baseline,commands,oracles)

    return root,packet,end,prep,oracles,seal,read


def synthetic(folder):
    root,packet,end,prep,oracles,seal,read = prepared_fixture(folder)
    result = read()
    check(len(result['rows']) == 9 and sum(r['retries_including_warmup'] for r in result['rows'].values()) == 2,
          'unexpected sealed replay result')
    check(result['capture_bounds_ns'] == [1000,65000] and len(result['elapsed_signature']) == 64,
          'unexpected synthetic sampler bounds/signature')
    check('accepted_wins' not in result,'receipt reader must not produce scores')
    with restore(end):
        seal(returncode=False)
        reject(read,'status or exit seal mismatch')
    alias_exit = folder/'aliased-exit.json'
    end.rename(alias_exit)
    try:
        end.symlink_to(alias_exit)
        reject(read,'missing/aliased receipt file')
    finally:
        end.unlink()
        alias_exit.rename(end)
    stderr = packet/'runner.stderr'
    with restore(stderr):
        stderr.write_bytes(b'tamper')
        reject(read,'status or exit seal mismatch')
    with restore(prep,end):
        write(prep,{'scope':'changed then resealed'})
        seal()
        reject(read,'status or exit seal mismatch')
    manifest, results = root/'manifest.json', root/'results.json'
    with restore(manifest,end):
        tampered = J(manifest)
        tampered['files'] = {}
        write(manifest,tampered)
        seal()
        reject(read,'prepared manifest drift')
    oracle = oracles['fasta'][0]
    with restore(oracle):
        oracle.write_bytes(oracle.read_bytes()+b'!')
        reject(read,'artifact pin mismatch')
    out = root/'trials/fasta/000-0-julia.stdout'
    with restore(out):
        out.write_bytes(out.read_bytes()+b'!')
        reject(read,'raw output mismatch')
    alias = folder/'hardlink'
    os.link(out,alias)
    try:
        reject(read,'missing/aliased receipt file')
    finally:
        alias.unlink()
    with restore(manifest,results,end):
        m, r = J(manifest), J(results)
        sample = m['measurement']['pair_loads']['binary-trees'][0]['samples'][0]
        sample['time_ns'] = 1000
        r['binary-trees']['pair_attempts'] = m['measurement']['pair_loads']['binary-trees']
        write(manifest,m)
        write(results,r)
        seal()
        reject(read,'unordered whole-window pair samples')
    from game_window_seal import audit

    def tamper_during_read(*args):
        value = audit(*args)
        end.write_bytes(end.read_bytes()+b'\n')
        return value

    with restore(end), patch('game_window_seal.audit',tamper_during_read):
        reject(read,'receipt changed during audit')
    check(read() == result,'control restoration did not recover exact snapshot')


def main():
    sys.addaudithook(no_child)
    with TemporaryDirectory(prefix='bender-game-seal-') as temp:
        synthetic(Path(temp).resolve())
    print('Game window seal: 9 synthetic rows, 10 refusal controls, no child processes or scores')


if __name__ == '__main__':
    main()

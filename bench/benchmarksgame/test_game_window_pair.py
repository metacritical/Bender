#!/usr/bin/env python3
"""AI-authored two-window replay; synthetic writer packets, no child processes."""
from copy import deepcopy
from pathlib import Path
import sys
from tempfile import TemporaryDirectory

from game_receipt_audit import ARMS, CASES, J
from game_window_pair import reconcile
from test_game_receipts import check, no_child, reject
from test_game_window_seal import prepared_fixture, restore, write


def run(folder):
    shared = folder/'fixtures'
    a = prepared_fixture(folder/'one',fixtures=shared)[-1]()
    b = prepared_fixture(folder/'two',fixtures=shared,sample_offset=100000,elapsed_offset=317)[-1]()
    final = reconcile(a,b)
    check(final['accepted_wins'] == 0 and final['windows'] == [a,b], 'pools or promotes samples')
    check(a['capture_bounds_ns'] == [1000,65000] and b['capture_bounds_ns'] == [101000,165000],
          'capture clock drift')
    check(all(w['rows'][case]['raw_elapsed_ns'][arm] == dict.fromkeys(range(6),v)
              for w,v in ((a,1000),(b,1317)) for case in CASES for arm in ARMS), 'lost raw observations')

    root, _, end, _, _, seal, read = prepared_fixture(folder/'three',fixtures=shared,sample_offset=200000)
    clone = read()
    reject(lambda:reconcile(a,clone),'duplicate ordered elapsed matrix')
    # Change only a warmup duration and re-seal. The raw reader still accepts
    # the writer schema, but the six accepted durations must not pass pairing.
    summary = root/'results.json'
    raw = root/'trials/fasta/-01-0-rust.json'
    with restore(summary,raw,end):
        combined, detail = J(summary), J(raw)
        first = combined['fasta']['runs'][0]
        check((first['pair'],first['attempt'],first['arm']) == (-1,0,'rust'),'warmup rotation changed')
        detail['elapsed_ns'] = first['elapsed_ns'] = first['elapsed_ns']+1
        write(summary,combined)
        write(raw,detail)
        seal()
        clone = read()
        check(clone['elapsed_signature'] != a['elapsed_signature'], 'negative control did not change full signature')
        reject(lambda:reconcile(a,clone),'duplicate clean elapsed matrix')

    reject(lambda:reconcile(b,a),'sample windows overlap, touch or are reversed')
    for bounds in ([60000,166000],[65000,166000]):
        reject(lambda:reconcile(a,{**b,'capture_bounds_ns':bounds}),'sample windows overlap, touch or are reversed')
    for key in ('root','receipt'):
        reject(lambda:reconcile(a,{**b,key:a[key]}),'reused measurement root or launch receipt')
    reject(lambda:reconcile(a,{**b,'root':a['receipt']}),'reused measurement root or launch receipt')
    reject(lambda:reconcile(a,{**b,'baseline_identity':'0'*64}),'different prepared build manifests')
    reject(lambda:reconcile(a,{**b,'sealed':{**b['sealed'],'results.json':a['sealed']['results.json']}}),
           'duplicate sealed window payload')
    drift = deepcopy(b)
    del drift['rows']['fasta']
    reject(lambda:reconcile(a,drift),'missing or extra benchmark row')
    drift = deepcopy(b)
    del drift['rows']['fasta']['raw_elapsed_ns']['julia'][5]
    reject(lambda:reconcile(a,drift),'invalid clean block set')
    drift = deepcopy(b)
    drift['rows']['fasta']['raw_elapsed_ns']['julia'][5] = True
    reject(lambda:reconcile(a,drift),'invalid clean block set')
    drift = deepcopy(b)
    samples = drift['rows']['fasta']['raw_elapsed_ns']['julia']
    samples[True] = samples.pop(1)
    reject(lambda:reconcile(a,drift),'invalid clean block set')
    reject(lambda:reconcile(a,{**b,'capture_bounds_ns':[True,200000]}),'invalid sample bounds')


def main():
    sys.addaudithook(no_child)
    with TemporaryDirectory(prefix='bender-game-pair-') as directory:
        run(Path(directory).resolve())
    print('Game window pair: 2 synthetic 9-row windows, 15 refusal controls, no child processes or scores')


if __name__ == '__main__':
    main()

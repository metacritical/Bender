#!/usr/bin/env python3
"""AI-authored read-only audit for the archived four-arm LRU receipt format.

Supply the preparation SHA-256 from a separately reviewed source. A digest
copied from the packet being audited is not an independent anchor. The audit
checks recorded consistency, not host sensor authenticity or work enrollment.
"""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import re
import sys

from lru_factorial import ARGS, ARMS, MAX_ELAPSED_NS, ORACLE, fields, require, schedule, summarize

sys.path.insert(0,str(Path(__file__).resolve().parents[3]/'benchmarksgame'))
from game_receipt_audit import H, J, equals, processes
from game_window_seal import canonical_dir, snapshot

CASE = 'lru-live-count'
EMPTY_SHA = 'e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855'
THREADS = {'BENDER_NUM_THREADS':'1','BENDER_JIT':'off','BENDER_NO_PROFILE':'1',
           'BENDER_LANES':'0','LC_ALL':'C'}


def digest(value):
    return isinstance(value,str) and re.fullmatch('[0-9a-f]{64}',value) is not None


def check_pins(pins):
    require(type(pins) is dict and pins,'missing prepared artifact pins')
    for name, expected in pins.items():
        path = Path(name)
        # Tool files can share inodes with other names on the OS volume.
        require(path.is_absolute() and path.is_file() and path.resolve(strict=True) == path
                and digest(expected) and H(path) == expected, f'prepared artifact drift: {name}')


def expected_launches(prep, root):
    require(fields(prep,'head','scope','pins','rows','args','timing_engine') and prep['args'] == ARGS,
            'invalid LRU preparation schema or arguments')
    require(fields(prep['rows'],CASE),'unexpected workload selection')
    row = prep['rows'][CASE]
    require(fields(row,'schedule','comparisons') and row['schedule'] == schedule()
            and fields(row['comparisons'],*ARMS), 'unexpected LRU schedule or arm set')
    check_pins(prep['pins'])
    require(isinstance(prep['head'],str) and re.fullmatch('[0-9a-f]{40}',prep['head']) is not None
            and isinstance(prep['scope'],str) and prep['scope']
            and isinstance(prep['timing_engine'],str) and prep['timing_engine'] in prep['pins'],
            'unidentified source revision or unpinned timing engine')
    oracle = ORACLE.read_bytes()
    expected_sha = sha256(oracle).hexdigest()
    launches, binaries, common = {}, set(), None
    for metadata in row['comparisons'].values():
        require(fields(metadata,'launch'),'unexpected comparator metadata')
    for arm in ARMS:
        launch = row['comparisons'][arm]['launch']
        require(fields(launch,'argv','cwd','env','oracle','output_sha256','output_bytes','stderr_sha256',
                       'comparison','tolerance'), f'{arm}: unexpected launch fields')
        argv, env = launch['argv'],launch['env']
        require(type(argv) is list and len(argv) == 3 and isinstance(argv[0],str) and argv[1:] == ARGS
                and argv[0] in prep['pins'] and launch['cwd'] == str(root), f'{arm}: unpinned launch')
        binary = Path(argv[0]).stat()
        identity = (binary.st_dev,binary.st_ino)
        require(identity not in binaries,'executable identity reused across arms')
        binaries.add(identity)
        require(type(env) is dict and all(isinstance(v,str) for v in env.values()) and
                all(env.get(k) == v for k,v in THREADS.items()), f'{arm}: unexpected launch environment')
        ref = launch['oracle']
        require(isinstance(ref,str) and prep['pins'].get(ref) == expected_sha and Path(ref).read_bytes() == oracle
                and launch['output_sha256'] == expected_sha and type(launch['output_bytes']) is int
                and launch['output_bytes'] == len(oracle) and launch['stderr_sha256'] == EMPTY_SHA
                and launch['comparison'] == 'exact' and type(launch['tolerance']) is int
                and launch['tolerance'] == 0, f'{arm}: wrong output contract')
        same = {k:v for k,v in launch.items() if k != 'argv'}
        require(common is None or equals(same,common),'arm launch settings differ')
        common = same
        launches[arm] = launch
    return launches,oracle


def preflight(windows):
    require(type(windows) is list and len(windows) == 2, 'expected two preflight windows')
    result = []
    for i, w in enumerate(windows,1):
        require(fields(w,'window','processes_over_15_percent') and type(w['window']) is int and w['window'] == i
                and not processes(w['processes_over_15_percent'],'excluded'), 'invalid or contaminated preflight')
        result.append({'window':i,'nonexempt_over_limit':0})
    return result


def trial_read(files, stem, launch, oracle, ns):
    z = J(files[stem+'.json'])
    require(fields(z,'argv','env','cwd','exit','elapsed_ns','stdout_sha256','stderr_sha256')
            and all(equals(z[k],launch[k]) for k in ('argv','env','cwd'))
            and type(z['exit']) is int and z['exit'] == 0, 'trial command or exit mismatch')
    require(type(z['elapsed_ns']) is type(ns) is int and 0 < ns <= MAX_ELAPSED_NS
            and z['elapsed_ns'] == ns, 'elapsed duration disagrees with raw receipt')
    require(z['stdout_sha256'] == launch['output_sha256'] and z['stderr_sha256'] == EMPTY_SHA
            and files[stem+'.stdout'].read_bytes() == oracle and files[stem+'.stderr'].read_bytes() == b'',
            'trial output bytes or hashes mismatch')
    return {k:z[k] for k in ('exit','stdout_sha256','elapsed_ns')}


def normalize(blocks, launches, oracle, files):
    plan = schedule()
    require(type(blocks) is list and len(plan) <= len(blocks) <= 2*len(plan), 'invalid number of attempts')
    rows, seen = [], set()
    for row in blocks:
        require(fields(row,'case','block','attempt','order','ns','samples','flagged') and row['case'] == CASE,
                'unexpected attempt schema')
        block, attempt = row['block'],row['attempt']
        require(type(block) is type(attempt) is int and 0 <= block < len(plan) and attempt in (0,1)
                and row['order'] == plan[block] and fields(row['ns'],*ARMS), 'attempt identity or arm mismatch')
        require((block,attempt) not in seen,'duplicate attempt identity')
        seen.add((block,attempt))
        trials = {}
        for arm in row['order']:
            stem = f'{CASE}-{block:03d}-{attempt}-{arm}'
            require(all(stem+'.'+s in files for s in ('json','stdout','stderr')), 'missing trial artifact')
            trials[arm] = trial_read(files,stem,launches[arm],oracle,row['ns'][arm])
        require(type(row['samples']) is list and row['samples'], 'missing raw pair samples')
        samples = []
        for sample in row['samples']:
            require(fields(sample,'time_ns','processes_over_15_percent'),'unexpected raw sample schema')
            readings = sample['processes_over_15_percent']
            processes(readings,'exempt')
            samples.append({'time_ns':sample['time_ns'], 'nonexempt_over_limit':sum(not p['exempt'] for p in readings)})
        rows.append({'block':block,'attempt':attempt,'order':row['order'],'trials':trials,
                     'flagged':row['flagged'],'samples':samples})
    require(len(files) == len(seen)*len(ARMS)*3,'extra trial artifacts')
    return rows


def audit(root, preparation_sha256):
    """Return observations only after raw files and independent pins agree."""
    root = Path(root)
    require(canonical_dir(root) and canonical_dir(root/'trials'),'missing or nonlocal run directory')
    require(digest(preparation_sha256),'expected an independently anchored preparation SHA-256')
    packet = {k:root/k for k in ('preparation.json','measurement.json')}
    files = {f.name:f for f in (root/'trials').iterdir()}
    require(len(files) <= 18*len(ARMS)*3, 'too many raw trial artifacts')
    try:
        nodes = set()
        outer = snapshot(packet,nodes)
        require(outer['preparation.json'][1] == preparation_sha256,'preparation digest mismatch')
        raw_snapshot = snapshot(files,nodes)
        prep, m = J(packet['preparation.json']), J(packet['measurement.json'])
        launches, oracle = expected_launches(prep,root)
        require(fields(m,'quiet_readings','blocks'),'unexpected measurement schema')
        result = summarize({'profile':'normalized-observation','args':prep['args'],
                            'preflight':preflight(m['quiet_readings']),
                            'attempts':normalize(m['blocks'],launches,oracle,files)})
        nodes = set()
        require(snapshot(packet,nodes) == outer and set(files) == {f.name for f in (root/'trials').iterdir()}
                and snapshot(files,nodes) == raw_snapshot, 'receipt changed during audit')
        check_pins(prep['pins'])
    except OSError as exc:
        raise ValueError(f'cannot read raw LRU packet: {exc}') from exc
    return {**result, 'preparation_sha256':preparation_sha256,
            'scope':'raw receipt consistency only; host quiet, runtime enrollment and repeat require independent review'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root',type=Path,help='absolute canonical path to the measured LRU directory')
    parser.add_argument('--preparation-sha256',required=True,help='digest from review, not from inspected bytes')
    args = parser.parse_args()
    try:
        print(json.dumps(audit(args.root,args.preparation_sha256),indent=2,allow_nan=False))
    except (ValueError,OSError) as exc:
        parser.exit(1,f'LRU raw audit refused: {exc}\n')


if __name__ == '__main__':
    main()

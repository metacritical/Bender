"""AI-authored read-only verification of a single sealed Game window.

Expected intent, unmeasured manifest, commands and oracles come from separately
reviewed preparation, never from the inspected packet. This validates recorded
consistency, not provenance authenticity, host quiet, or benchmark equivalence.
"""
import hashlib
import json
from pathlib import Path
import re
import stat

from game_receipt_audit import CASES, H, J, audit, equals, fields, need

PAYLOAD = ('manifest.json','preparation.json','results.json')
LOCAL = ('intent.json','started.json','runner.stdout','runner.stderr')
QUALIFICATION = 'wrapper status alone does not imply accepted trials; run the independent raw audit and scorecard'


def canonical_dir(path):
    return path.is_absolute() and path.is_dir() and path.resolve(strict=True) == path


def snapshot(files, nodes):
    """Hash only regular, singly linked files; fail on inode reuse or drift."""
    out = {}
    for key,path in files.items():
        before = path.lstat()
        inode = (before.st_dev,before.st_ino)
        need(stat.S_ISREG(before.st_mode) and before.st_nlink == 1 and inode not in nodes,
             f'missing/aliased receipt file: {path.name}')
        nodes.add(inode)
        digest = H(path)
        after = path.lstat()
        need((after.st_dev,after.st_ino,after.st_nlink,after.st_size,after.st_mtime_ns)
             == (*inode,1,before.st_size,before.st_mtime_ns), f'receipt changed during hash: {path.name}')
        out[key] = (inode,digest)
    return out


def trial_tree(root,nodes):
    path = root/'trials'
    need(canonical_dir(path),'nonlocal trial tree')
    files = {}
    for f in path.rglob('*'):
        mode = f.lstat().st_mode
        need(stat.S_ISDIR(mode) or stat.S_ISREG(mode),'aliased/nonregular trial evidence')
        if stat.S_ISREG(mode):
            files[str(f.relative_to(path))] = f
    return snapshot(files,nodes)


def verify_artifacts(baseline, oracles):
    wanted = baseline.get('files')
    need(isinstance(wanted,dict) and wanted, 'missing independently prepared artifact pins')
    for oracle,stdin in oracles.values():
        need(str(oracle) in wanted and (stdin is None or str(stdin) in wanted), 'unpinned oracle or stdin')
    known = {}
    for name,digest in wanted.items():
        f = Path(name)
        need(f.is_absolute() and f.resolve(strict=True) == f and f.is_file()
             and isinstance(digest,str) and re.fullmatch('[0-9a-f]{64}',digest) is not None,
             f'nonlocal or invalid artifact pin: {name}')
        before = f.stat()
        need(H(f) == digest, f'artifact pin mismatch: {name}')
        after = f.stat()
        identity = (before.st_dev,before.st_ino,before.st_mtime_ns,before.st_size)
        need(identity == (after.st_dev,after.st_ino,after.st_mtime_ns,after.st_size),
             f'artifact changed during hash: {name}')
        known[name] = identity
    return known


def read_window(receipt, launch_dir, intent, baseline, commands, oracles):
    """Return one verified observation packet, with no targets, ratios or scores.

    `baseline` is the parsed prelaunch manifest with its full expected file map,
    including oracles and input files; caller still owns artifact/file pin and
    runtime enrollment policy. On-disk claims alone cannot supply these anchors.
    """
    launch_dir, receipt = Path(launch_dir), Path(receipt)
    root = Path(intent['root'])
    need(canonical_dir(launch_dir) and canonical_dir(receipt) and receipt.parent == launch_dir
         and receipt.name.startswith('run-') and canonical_dir(root) and receipt != root,
         'nonlocal launch receipt or measurement root')
    need(isinstance(baseline,dict) and 'measurement' in baseline and baseline['measurement'] is None,
         'invalid independently prepared manifest')
    paths = {**{k:root/k for k in PAYLOAD}, **{k:receipt/k for k in (*LOCAL,'exit.json')}}
    need(all(p.exists() or p.is_symlink() for p in paths.values()),'missing receipt file')
    nodes = set()
    original = snapshot(paths,nodes)
    hashes = {k:v[1] for k,v in original.items() if k != 'exit.json'}
    need(equals(J(paths['intent.json']),intent),'launch intent does not match prepared root')
    started = J(paths['started.json'])
    need(fields(started,{'pid','state'}) and type(started['pid']) is int and started['pid'] > 0
         and started['state'] == 'spawned, not qualified','invalid started record')
    template = {'outcome':'returned; receipts unqualified','returncode':0,'child_disposition':'reaped',
                'file_hashes_after':hashes,'root_spent':True,'postpins_verified':True,'qualification':QUALIFICATION}
    need(equals(J(paths['exit.json']),template) and
         hashes['preparation.json'] == intent['root_before']['preparation.json'], 'launcher status or exit seal mismatch')
    m = J(paths['manifest.json'])
    need(isinstance(m,dict) and 'measurement' in m and equals({**m,'measurement':None},baseline),
         'prepared manifest drift')
    artifacts = verify_artifacts(baseline,oracles)
    trials = trial_tree(root,nodes)
    rows = audit(root,commands,oracles)
    stamps = [s['time_ns'] for case in CASES for attempt in m['measurement']['pair_loads'][case]
              for s in attempt['samples']]
    need(stamps and all(type(s) is int and s > 0 for s in stamps)
         and all(a < b for a,b in zip(stamps,stamps[1:])),'unordered whole-window pair samples')
    results = J(paths['results.json'])
    observed = [[r['elapsed_ns'] for r in results[case]['runs']] for case in CASES]
    signature = hashlib.sha256(json.dumps(observed,separators=(',',':')).encode()).hexdigest()
    final_nodes = set()
    need(snapshot(paths,final_nodes) == original and trial_tree(root,final_nodes) == trials,
         'receipt changed during audit')
    need(verify_artifacts(baseline,oracles) == artifacts,'prepared artifact changed during audit')
    return {'root':str(root),'receipt':str(receipt),'capture_bounds_ns':[stamps[0],stamps[-1]],
            'elapsed_signature':signature,'sealed':hashes,'rows':rows,
            'baseline_identity':hashlib.sha256(json.dumps(baseline,sort_keys=True,allow_nan=False,
                                                         separators=(',',':')).encode()).hexdigest()}

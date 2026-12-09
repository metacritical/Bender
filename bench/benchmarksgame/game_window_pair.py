"""AI-authored, observation-only reconciliation of two audited Game windows."""
import hashlib
import json
import re
from pathlib import Path

from game_receipt_audit import ARMS, CASES, fields, need
from game_window_seal import LOCAL, PAYLOAD


def digest(value):
    return isinstance(value,str) and re.fullmatch('[0-9a-f]{64}',value) is not None


def clean_signature(window):
    rows = window['rows']
    need(fields(rows,set(CASES)),'missing or extra benchmark row')
    blocks = set(range(6))
    ordered = []
    for case in CASES:
        row = rows[case]
        need(fields(row,{'raw_elapsed_ns','retries_including_warmup'}),'invalid audited row')
        retries = row['retries_including_warmup']
        need(type(retries) is int and 0 <= retries <= 7,'invalid retry count')
        times = row['raw_elapsed_ns']
        need(fields(times,set(ARMS)),'missing or extra benchmark arm')
        for arm in ARMS:
            samples = times[arm]
            need(fields(samples,blocks) and all(type(k) is int for k in samples)
                 and all(type(v) is int and v > 0 for v in samples.values()),'invalid clean block set')
            ordered.append([samples[i] for i in range(6)])
    return hashlib.sha256(json.dumps(ordered,separators=(',',':')).encode()).hexdigest()


def validate_window(window):
    need(fields(window,{'root','receipt','capture_bounds_ns','elapsed_signature','sealed','rows','baseline_identity'}),
         'invalid audited window shape')
    for k in ('root','receipt'):
        path = window[k]
        need(isinstance(path,str) and Path(path).is_absolute() and str(Path(path)) == path
             and '..' not in Path(path).parts,'invalid audited directory')
    need(window['root'] != window['receipt'],'same directory is both root and receipt')
    need(all(digest(window[k]) for k in ('elapsed_signature','baseline_identity')) and
         fields(window['sealed'],set(LOCAL+PAYLOAD)) and all(map(digest,window['sealed'].values())),
         'invalid audited seal or digest')
    t = window['capture_bounds_ns']
    need(isinstance(t,list) and len(t) == 2 and all(type(v) is int and v > 0 for v in t)
         and t[0] <= t[1], 'invalid sample bounds')
    return clean_signature(window)


def reconcile(primary, replica):
    """Accept only in-memory results of read_window, not untrusted JSON records.

    Comparing checked baseline manifests is not a substitute for independent
    runtime/toolchain enrollment and normalized argv/env/work review. Sample
    disjointness does not establish physical host or execution independence.
    """
    clean = [validate_window(w) for w in (primary,replica)]
    need(len({w[k] for w in (primary,replica) for k in ('root','receipt')}) == 4,
         'reused measurement root or launch receipt')
    need(primary['baseline_identity'] == replica['baseline_identity'],'different prepared build manifests')
    need(all(primary['sealed'][k] != replica['sealed'][k] for k in ('manifest.json','results.json')),
         'duplicate sealed window payload')
    need(primary['elapsed_signature'] != replica['elapsed_signature'],'duplicate ordered elapsed matrix')
    need(clean[0] != clean[1],'duplicate clean elapsed matrix')
    need(primary['capture_bounds_ns'][1] < replica['capture_bounds_ns'][0],
         'sample windows overlap, touch or are reversed')
    return {'scope':'disjoint recorded samples only; host independence and work equivalence require separate review',
            'accepted_wins':0, 'windows':[primary,replica]}

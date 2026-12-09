"""AI-authored offline 2×2 LRU design and normalized observation reader.

No executable is launched here. A separate raw audit must verify launch pins,
argv/env, output bytes, sensor readings and probes before producing normalized
observations. This reader cannot certify those inputs or a quiet window.
"""
from fractions import Fraction
from hashlib import sha256
from pathlib import Path
from statistics import median

ARMS = ('stock', 'count', 'limbs', 'both')
CONTRASTS = (('count','stock'), ('limbs','stock'), ('both','stock'),
             ('both','count'), ('both','limbs'))
ARGS = ['1000', '10000000']
# The extended runner uses 240 seconds, distinct from the Game panel.
MAX_ELAPSED_NS = 240 * 10**9
ORACLE = Path(__file__).with_name('expected') / '1000_10000000_out'


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def fields(obj, *names):
    return type(obj) is dict and obj.keys() == set(names)


def schedule():
    """One excluded warmup, then four Williams rows and their reversals."""
    forward = [[ARMS[(j+i)%4] for j in (0,1,3,2)] for i in range(4)]
    return [list(reversed(ARMS)), *forward, *[row[::-1] for row in forward]]


def trial_ns(trial, digest):
    require(fields(trial,'exit','stdout_sha256','elapsed_ns'), 'unexpected trial fields')
    require(type(trial['exit']) is int and trial['exit'] == 0, 'trial did not exit successfully')
    require(trial['stdout_sha256'] == digest, 'trial output digest differs from canonical LRU output')
    ns = trial['elapsed_ns']
    require(type(ns) is int and 0 < ns <= MAX_ELAPSED_NS, 'invalid elapsed duration')
    return ns


def read_attempt(row, block, retry, order, digest, last_stamp):
    require(fields(row,'block','attempt','order','trials','samples','flagged') and
            type(row['block']) is type(row['attempt']) is int and
            (row['block'],row['attempt'],row['order']) == (block,retry,order),
            'attempt order or identity mismatch')
    require(fields(row['trials'],*ARMS), 'missing or extra trial arm')
    # Failed children veto the packet even if this block is contaminated.
    times = {arm:trial_ns(row['trials'][arm],digest) for arm in order}
    dirty = False
    samples = row['samples']
    require(type(samples) is list and samples, 'missing attempt samples')
    for sample in samples:
        require(fields(sample,'time_ns','nonexempt_over_limit') and
                type(sample['time_ns']) is type(sample['nonexempt_over_limit']) is int and
                sample['time_ns'] > last_stamp and sample['nonexempt_over_limit'] >= 0,
                'invalid sample counts or capture order')
        last_stamp = sample['time_ns']
        dirty |= sample['nonexempt_over_limit'] > 0
    require(row['flagged'] is dirty, 'contamination flag disagrees with samples')
    return times, dirty, last_stamp


def clean_blocks(attempts, digest):
    require(type(attempts) is list, 'expected ordered attempt list')
    rows, selected, last = iter(attempts), {}, 0
    for block, order in enumerate(schedule()):
        for retry in range(2):
            row = next(rows,None)
            require(row is not None, 'missing scheduled attempt')
            times, dirty, last = read_attempt(row,block,retry,order,digest,last)
            if not dirty:
                if block:
                    selected[block] = times
                break
        else:
            raise ValueError('both attempts contaminated')
    end = object()
    require(next(rows,end) is end, 'extra attempt after schedule')
    return selected


def describe(values):
    return {'block_ratios':list(map(str,values)), 'median':str(median(values)),
            'range':[str(min(values)), str(max(values))]}


def summarize(packet):
    """Analyze one normalized four-arm window.

    The packet provides a profile, canonical argv tail, two preflight counts,
    and an ordered attempt stream. Each attempt carries all four trial
    records and ordered sampler counts, including for discarded attempts.
    Per-window provenance and raw sampling remain the caller's responsibility.
    """
    require(fields(packet,'profile','args','preflight','attempts') and packet['args'] == ARGS,
            'not the canonical LRU performance workload')
    require(packet['profile'] in ('synthetic','normalized-observation'), 'unknown observation profile')
    windows = packet['preflight']
    require(type(windows) is list and len(windows) == 2, 'expected two preflight windows')
    for i, window in enumerate(windows,1):
        require(fields(window,'window','nonexempt_over_limit') and type(window['window']) is int
                and window['window'] == i and type(window['nonexempt_over_limit']) is int
                and window['nonexempt_over_limit'] == 0, 'invalid or contaminated preflight')
    blocks = clean_blocks(packet['attempts'],sha256(ORACLE.read_bytes()).hexdigest())
    ratios = {f'{n}/{d}':describe([Fraction(t[n],t[d]) for t in blocks.values()])
              for n,d in CONTRASTS}
    interaction = [Fraction(t['both']*t['stock'],t['count']*t['limbs']) for t in blocks.values()]
    return {'scope':'normalized observations only; requires independent raw audit and quiet-window review',
            'profile':packet['profile'], 'accepted_wins':0, 'raw_ns_by_block':blocks,
            'paired_contrasts':ratios,
            'multiplicative_interaction':{'formula':'both * stock / (count * limbs)',
                                          **describe(interaction)}}

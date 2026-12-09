"""AI-authored provisional Game ratios; never enrolls or promotes a result."""
from fractions import Fraction
from itertools import combinations_with_replacement
from math import factorial, prod

from game_receipt_audit import ARMS, CASES, need
from game_window_pair import reconcile
from game_work_policy import report as reviewed_policy

# Explicit thresholds for the reviewed local profile. C/Rust remain proposals.
TARGETS = {
    'julia': ('<', Fraction(1), False),
    'sbcl': ('<', Fraction(1), False),
    'sbcl-best': ('<', Fraction(1), False),
    'c': ('<=', Fraction(6, 5), True),
    'rust': ('<=', Fraction(6, 5), True),
}
SIZE = 6
DRAWS = SIZE**SIZE


def middle(xs):
    return (xs[SIZE//2-1]+xs[SIZE//2])/2


def distribution(ratios):
    # Enumerate sorted index draws and weight each by the number of orderings.
    need(len(ratios) == SIZE and all(isinstance(v,Fraction) and v > 0 for v in ratios),
         'expected six positive exact paired ratios')
    xs = sorted(ratios)
    weights = {}
    for indices in combinations_with_replacement(range(SIZE),SIZE):
        multiplicity = factorial(SIZE)//prod(factorial(indices.count(i)) for i in set(indices))
        value = (xs[indices[SIZE//2-1]]+xs[indices[SIZE//2]])/2
        weights[value] = weights.get(value,0)+multiplicity
    need(sum(weights.values()) == DRAWS,'incomplete bootstrap draw distribution')
    return middle(xs),sorted(weights.items())


def limits(weighted):
    # Exact inverse-CDF percentiles (2.5%, 97.5%), no interpolation or PRNG.
    ranks = [(DRAWS*k+39)//40 for k in (1,39)]
    out, seen = [], 0
    for value, weight in weighted:
        seen += weight
        while len(out) < len(ranks) and seen >= ranks[len(out)]:
            out.append(value)
    need(len(out) == len(ranks), 'incomplete bootstrap percentile interval')
    return tuple(out)


def verdict(interval, op, threshold):
    lo, hi = interval
    if op == '<':
        return 'within' if hi < threshold else 'outside' if lo >= threshold else 'inconclusive'
    if op == '<=':
        return 'within' if hi <= threshold else 'outside' if lo > threshold else 'inconclusive'
    raise ValueError('unsupported threshold relation')


def window_screen(row, arm, target):
    samples = row['raw_elapsed_ns']
    ratios = [Fraction(samples[ARMS[0]][i],samples[arm][i]) for i in range(SIZE)]
    center, weights = distribution(ratios)
    interval = limits(weights)
    result = {'paired_ratios':list(map(str,ratios)), 'median':str(center),
              'percentile_interval_95':list(map(str,interval))}
    if target is not None:
        result['screen'] = verdict(interval,*target[:2])
    return result


def screen(primary, replica):
    """Conditionally screen two in-memory read_window results; do not enroll builds.

    Same baseline hashes and checked source pins are necessary but do not
    establish matched executable work or independent host quiet. This advisory
    function must not be used as an approval gate; it always reports zero wins.
    Ratios and threshold values are serialized as exact rational strings.
    """
    pair = reconcile(primary,replica)
    policy = reviewed_policy()
    need(tuple(policy['rows']) == CASES and tuple(TARGETS) == ARMS[1:], 'benchmark policy scope drift')
    cells = {}
    for case in CASES:
        row = policy['rows'][case]['comparators']
        need(tuple(row) == ARMS[1:], 'benchmark comparator policy drift')
        cells[case] = {}
        for arm, metadata in row.items():
            classification = metadata['classification']
            need(classification in ('logical-work','excluded-semantics','excluded-distinct-allocation',
                                    'excluded-rules','separate-fp-variant'), 'unrecognized work classification')
            target = TARGETS[arm] if classification == 'logical-work' else None
            windows = [window_screen(w['rows'][case],arm,target) for w in pair['windows']]
            if target is None:
                disposition = 'descriptive only; not comparable under reviewed policy'
            elif [w['screen'] for w in windows] != ['within','within']:
                disposition = 'target not jointly supported'
            elif target[2]:
                disposition = 'conditional within target in both windows; C/Rust threshold and runtime enrollment unconfirmed'
            else:
                disposition = 'conditional within target in both windows; runtime enrollment and independent quiet review required'
            cells[case][arm] = {**metadata, 'target':None if target is None else
                                {'op':target[0],'ratio':str(target[1]),'provisional':target[2]},
                                'per_window':windows, 'disposition':disposition, 'accepted_win':False}
    return {'scope':'conditional exact percentile screens; not runtime enrollment, replication proof or wins',
            'runtime_enrolled':False,
            'method':'six paired ratios per window, exhaustive bootstrap median percentile interval (2.5%, 97.5%)',
            'historical_profile':policy['historical_profile'],
            'windows':[{k:w[k] for k in ('root','receipt','capture_bounds_ns','baseline_identity')}
                       for w in pair['windows']], 'accepted_wins':0, 'rows':cells}

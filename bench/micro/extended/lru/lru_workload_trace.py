"""AI-authored independent ordered oracle for a bounded stock LRU stream.

The model observes each put and get separately. It uses Python integer
arithmetic for the two seed streams and does not import Bender transforms,
runner code, or cached output. No timings or native route claims are made.
"""
from collections import OrderedDict


CASES = ((1, 32), (2, 128), (7, 257), (77, 1024))


def step(seed):
    return (1103515245 * seed + 12345) % (1 << 31)


def oracle(cap, n):
    """Return exact post-put and post-get observations and stock hit/miss totals."""
    if type(cap) is not int or cap <= 0 or type(n) is not int or n < 0:
        raise ValueError('LRU trace requires positive integer capacity and nonnegative count')
    state = OrderedDict()
    modulus = cap * 10
    seed0, seed1 = 0, 1
    hits = 0
    records = []
    for i in range(n):
        seed0 = step(seed0)
        key = seed0 % modulus
        evicted = '-'
        if key in state:
            state.move_to_end(key)
        elif len(state) == cap:
            victim, _ = state.popitem(last=False)
            evicted = str(victim)
        state[key] = key
        keys = ','.join(map(str, state))
        records.append(f'P {i} {seed0} {key} {evicted}|{keys}\n')

        seed1 = step(seed1)
        key = seed1 % modulus
        result = '-'
        if key in state:
            hits += 1
            result = str(state[key])
            state.move_to_end(key)
        keys = ','.join(map(str, state))
        records.append(f'G {i} {seed1} {key} {result}|{keys}\n')

    records.append(f'{hits}\n{n-hits}\n')
    return ''.join(records).encode('ascii')

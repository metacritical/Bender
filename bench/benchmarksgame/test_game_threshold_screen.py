#!/usr/bin/env python3
"""AI-authored exact statistic and per-cell policy controls; no real launches."""
from collections import Counter
from fractions import Fraction
from itertools import product
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from unittest.mock import patch

from game_receipt_audit import ARMS, CASES
from game_threshold_screen import distribution, limits, screen, verdict, window_screen
from game_work_policy import report
from test_game_receipts import check, no_child, reject
from test_game_window_seal import prepared_fixture


def statistics():
    for raw in ((1,1,2,3,3,19),(1,2,2,2,2,4)):
        xs = [Fraction(x,3) for x in raw]
        ordered = Counter()
        for draw in product(xs,repeat=6):
            values = sorted(draw)
            ordered[(values[2]+values[3])/2] += 1
        center, weights = distribution(xs)
        check(dict(weights) == ordered,'weighted bootstrap differs from exhaustive ordered draws')
        expanded = sorted(ordered.elements())
        check(limits(weights) == (expanded[1166],expanded[45489]),'percentile ranks differ')
        check(center == (xs[2]+xs[3])/2,'incorrect observed median')
    value = Fraction(1)
    check(verdict((value,value),'<',value) == 'outside','strict parity accepted')
    limit = Fraction(6,5)
    check(verdict((limit,limit),'<=',limit) == 'within','inclusive boundary refused')
    check(verdict((Fraction(9,10),Fraction(11,10)),'<',value) == 'inconclusive','mixed interval')
    n = 10**17
    row = {'raw_elapsed_ns':{'bender-native':dict.fromkeys(range(6),n-1),'julia':dict.fromkeys(range(6),n)}}
    check(window_screen(row,'julia',('<',Fraction(1),False))['screen'] == 'within','rounded-away strict win boundary')
    row = {'raw_elapsed_ns':{'bender-native':dict.fromkeys(range(6),6*n+1),'c':dict.fromkeys(range(6),5*n)}}
    check(window_screen(row,'c',('<=',Fraction(6,5),True))['screen'] == 'outside','rounded-away excess over provisional target')


def replay(folder):
    fixtures = folder/'fixtures'
    a = prepared_fixture(folder/'one',fixtures=fixtures)[-1]()
    b = prepared_fixture(folder/'two',fixtures=fixtures,sample_offset=100000,elapsed_offset=317)[-1]()
    # Preserve the writer's sealed timing evidence. Both synthetic packets
    # happen to have equal arm durations within each window; use additional
    # pure statistic controls above for nonconstant ratios.
    result = screen(a,b)
    total = 0
    for case,cells in result['rows'].items():
        check(set(cells) == set(ARMS[1:]),'missing treated comparator')
        for arm,cell in cells.items():
            check(cell['accepted_win'] is False and len(cell['per_window']) == 2,'unexpected outcome promotion')
            total += 1
            if cell['classification'] != 'logical-work':
                check(cell['target'] is None and all('screen' not in w for w in cell['per_window']),
                      'excluded cell was screened')
            else:
                wanted = 'within' if arm in ('c','rust') else 'outside'
                check([w['screen'] for w in cell['per_window']] == [wanted,wanted],'incorrect parity screen')
                check(cell['target']['provisional'] == (arm in ('c','rust')),'target provisional marker drift')
    check(tuple(result['rows']) == CASES and total == 45 and result['accepted_wins'] == 0,
          'unqualified score or shape')
    policy = report()
    policy['rows']['fasta']['comparators']['julia']['classification'] = 'unknown'
    with patch('game_threshold_screen.reviewed_policy',return_value=policy):
        reject(lambda:screen(a,b),'unrecognized work classification')
    reject(lambda:screen(a,a),'reused measurement root or launch receipt')


def main():
    sys.addaudithook(no_child)
    statistics()
    with TemporaryDirectory(prefix='bender-game-screen-') as directory:
        replay(Path(directory).resolve())
    print('Game threshold screens: exact ordered-draw controls, 45 synthetic cells, zero wins')


if __name__ == '__main__':
    main()

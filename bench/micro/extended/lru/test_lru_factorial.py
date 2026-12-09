#!/usr/bin/env python3
"""AI-authored synthetic schedule, retry, and paired factorial checks."""
from collections import Counter
from hashlib import sha256
from statistics import median
import unittest

import lru_factorial as model

# The fixture uses a literal known oracle, not the reader's file lookup.
EXPECTED = sha256(b'1001697\n8998303\n').hexdigest()
ORDER = (
    'both limbs count stock',
    'stock count both limbs', 'count limbs stock both',
    'limbs both count stock', 'both stock limbs count',
    'limbs both count stock', 'both stock limbs count',
    'stock count both limbs', 'count limbs stock both',
)


def packet(retry=None):
    rows = []
    for block, order in enumerate(ORDER):
        for attempt in range(2 if block == retry else 1):
            dirty = block == retry and attempt == 0
            durations = (1000,800,900,720) if block and not dirty else (1,2,3,4)
            trials = {arm:{'exit':0,'elapsed_ns':ns,'stdout_sha256':EXPECTED}
                      for arm,ns in zip(('stock','count','limbs','both'),durations)}
            rows.append({'block':block,'attempt':attempt,'order':order.split(),'trials':trials,
                         'samples':[{'time_ns':100+len(rows),'nonexempt_over_limit':int(dirty)}],
                         'flagged':dirty})
    return {'profile':'synthetic','args':['1000','10000000'],'attempts':rows,
            'preflight':[{'window':i,'nonexempt_over_limit':0} for i in (1,2)]}


class Factorial(unittest.TestCase):
    def test_frozen_schedule_and_balance(self):
        rows = model.schedule()
        self.assertEqual([' '.join(r) for r in rows],list(ORDER))
        measured = rows[1:]
        for column in zip(*measured):
            self.assertEqual(Counter(column),dict.fromkeys(model.ARMS,2))
        edges = Counter((a,b) for row in measured for a,b in zip(row,row[1:]))
        self.assertEqual(edges,{(a,b):2 for a in model.ARMS for b in model.ARMS if a != b})

    def test_retry_and_warmup_never_leak(self):
        for retry in (None,0,3,8):
            with self.subTest(retry=retry):
                result = model.summarize(packet(retry))
                self.assertEqual(list(result['raw_ns_by_block']),list(range(1,9)))
                self.assertTrue(all(t['stock'] == 1000 for t in result['raw_ns_by_block'].values()))
                contrasts = result['paired_contrasts']
                for key, expected in {'count/stock':'4/5','limbs/stock':'9/10','both/stock':'18/25',
                                      'both/count':'9/10','both/limbs':'4/5'}.items():
                    self.assertEqual(contrasts[key]['block_ratios'],[expected]*8)
                self.assertEqual(result['multiplicative_interaction']['median'],'1')
                self.assertEqual(result['accepted_wins'],0)

    def test_interaction_uses_joint_blocks(self):
        p = packet()
        # Marginal medians are not a substitute for pairing the same block.
        samples = ((100,100,400,400),(100,200,200,400),
                   (100,400,100,400),(100,100,100,100),
                   (100,100,100,100),(100,100,100,100),
                   (100,200,100,200),(100,100,200,200))
        for row, durations in zip(p['attempts'][1:],samples):
            for arm, value in zip(model.ARMS,durations):
                row['trials'][arm]['elapsed_ns'] = value
        p['attempts'][-1]['trials']['both']['elapsed_ns'] = 300
        interaction = model.summarize(p)['multiplicative_interaction']
        self.assertEqual(interaction['block_ratios'],['1']*7+['3/2'])
        self.assertEqual(interaction['median'],'1')
        self.assertEqual(interaction['range'],['1','3/2'])
        stock, count, limbs, both = map(median,zip(*samples[:-1], (100,100,200,300)))
        self.assertNotEqual(both*stock,count*limbs)

    def test_malformed_observations(self):
        for mutate,message in (
            (lambda p:p.update(profile='unknown'),'profile'),
            (lambda p:p.update(args=['100','10000']),'canonical'),
            (lambda p:p['preflight'].pop(),'two preflight'),
            (lambda p:p['preflight'][1].update(nonexempt_over_limit=1),'contaminated preflight'),
            (lambda p:p['attempts'].pop(0),'identity mismatch'),
            (lambda p:p['attempts'].pop(),'missing scheduled attempt'),
            (lambda p:p['attempts'].append(None),'extra attempt'),
            (lambda p:p['attempts'][1].update(block=True),'identity mismatch'),
            (lambda p:p['attempts'][1]['order'].reverse(),'identity mismatch'),
            (lambda p:p['attempts'][1]['trials'].pop('count'),'trial arm'),
            (lambda p:p['attempts'][1]['trials']['stock'].update(elapsed_ns=True),'elapsed duration'),
            (lambda p:p['attempts'][1]['trials']['stock'].update(elapsed_ns=120*10**9+1),'elapsed duration'),
            (lambda p:p['attempts'][1]['trials']['stock'].update(exit=False),'exit successfully'),
            (lambda p:p['attempts'][1]['trials']['stock'].update(stdout_sha256='0'*64),'output digest'),
            (lambda p:p['attempts'][1].update(samples=[]),'missing attempt samples'),
            (lambda p:p['attempts'][1]['samples'][0].update(time_ns=100),'capture order'),
            (lambda p:p['attempts'][1].update(flagged=True),'flag disagrees'),
        ):
            with self.subTest(message=message):
                p = packet()
                mutate(p)
                with self.assertRaisesRegex(ValueError,message):
                    model.summarize(p)
        p = packet(retry=3)
        p['attempts'][4]['samples'][0]['nonexempt_over_limit'] = 1
        p['attempts'][4]['flagged'] = True
        with self.assertRaisesRegex(ValueError,'both attempts contaminated'):
            model.summarize(p)
        p['attempts'][3]['trials']['stock']['exit'] = 1
        with self.assertRaisesRegex(ValueError,'exit successfully'):
            model.summarize(p)


if __name__ == '__main__':
    unittest.main()

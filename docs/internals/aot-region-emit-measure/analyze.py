#!/usr/bin/env python3
import collections,json,math,statistics,random
from pathlib import Path
D=Path(__file__).resolve().parent;rows=[json.loads(s) for s in (D/'raw.jsonl').read_text().splitlines()];b=collections.defaultdict(dict)
for r in rows:
 if r.get('phase')=='timed':b[r['block']][r['arm']]=r
arms=[a['arm'] for a in rows[0]['arms']];blocks=list(b.values());assert len(blocks)==24 and all(set(x)==set(arms) for x in blocks);rng=random.Random(20261118);out={'blocks':24,'medians':{},'ratios':{}}
for a in arms:out['medians'][a]={k:statistics.median(x[a][k] for x in blocks) for k in ('seconds','instructions','cycles')}
for a,c in [('proof-resident','hand'),('proof-wide','proof-resident'),('proof-guard','hand')]:
 out['ratios'][a+'/'+c]={}
 for k in ('seconds','instructions','cycles'):
  v=[math.log(x[a][k]/x[c][k]) for x in blocks];s=sorted(statistics.mean(rng.choices(v,k=24)) for _ in range(10000));out['ratios'][a+'/'+c][k]={'ratio':math.exp(statistics.mean(v)),'ci95':[math.exp(s[249]),math.exp(s[9749])]}
print(json.dumps(out,indent=2))

#!/usr/bin/env python3
import json,statistics,math,random,collections
from pathlib import Path
D=Path(__file__).resolve().parent;rows=[json.loads(s) for s in (D/'raw.jsonl').read_text().splitlines()];d=collections.defaultdict(dict)
for r in rows:
 if r.get('phase')=='timed':d[r['block']][r['arm']]=r
assert len(d)==24 and all(set(x)=={'eager','deferred'} for x in d.values());b=list(d.values());rng=random.Random(20261118);out={'blocks':len(b),'medians':{},'ratios':{}}
for a in ['eager','deferred']:out['medians'][a]={k:statistics.median(x[a][k] for x in b) for k in ('seconds','instructions','cycles')}
for k in ('seconds','instructions','cycles'):
 v=[math.log(x['deferred'][k]/x['eager'][k]) for x in b];s=sorted(statistics.mean(rng.choices(v,k=24)) for _ in range(10000));out['ratios'][k]={'ratio':math.exp(statistics.mean(v)),'ci95':[math.exp(s[249]),math.exp(s[9749])]}
v=[(x['eager']['seconds']-x['deferred']['seconds'])*1000 for x in b];s=sorted(statistics.mean(rng.choices(v,k=24)) for _ in range(10000));out['eager_minus_deferred_ms']={'mean':statistics.mean(v),'ci95':[s[249],s[9749]]};print(json.dumps(out,indent=2))

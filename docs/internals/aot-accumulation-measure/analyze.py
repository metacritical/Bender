#!/usr/bin/env python3
import json,collections,statistics,random,math
from pathlib import Path
D=Path(__file__).resolve().parent;r=[json.loads(s) for s in (D/'raw.jsonl').read_text().splitlines()];out={};rng=random.Random(20261118)
for extra in (0,1):
 d=collections.defaultdict(dict)
 for x in r:
  if x.get('phase')=='timed' and x['extra']==extra:d[x['block']][x['arm']]=x
 b=list(d.values());assert len(b)==24 and all(set(x)=={'generic','resident'} for x in b);o={'blocks':len(b),'medians':{},'ratio':{}}
 for a in ('generic','resident'):o['medians'][a]={k:statistics.median(x[a][k] for x in b) for k in ('seconds','instructions','cycles')}
 for k in ('seconds','instructions','cycles'):
  v=[math.log(x['resident'][k]/x['generic'][k]) for x in b];s=sorted(statistics.mean(rng.choices(v,k=24)) for _ in range(10000));o['ratio'][k]={'ratio':math.exp(statistics.mean(v)),'ci95':[math.exp(s[249]),math.exp(s[9749])]}
 v=[(x['generic']['seconds']-x['resident']['seconds'])*1000 for x in b];s=sorted(statistics.mean(rng.choices(v,k=24)) for _ in range(10000));o['recovered_ms']={'mean':statistics.mean(v),'ci95':[s[249],s[9749]]};out['branch-weighted' if extra==0 else 'branch-extra']=o
print(json.dumps(out,indent=2))

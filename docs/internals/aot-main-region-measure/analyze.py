#!/usr/bin/env python3
import json,statistics,math,random,collections
from pathlib import Path
D=Path(__file__).resolve().parent;r=[json.loads(s) for s in (D/'raw.jsonl').read_text().splitlines()];d=collections.defaultdict(dict)
for x in r:
 if x.get('phase')=='timed':d[x['block']][x['arm']]=x
b=list(d.values());assert len(b)==24 and all(set(x)=={'control','main-region','sbcl-inline'} for x in b);rng=random.Random(20261118);out={'blocks':24,'medians':{},'ratios':{}}
for a in ('control','main-region','sbcl-inline'):out['medians'][a]={k:statistics.median(x[a][k] for x in b) for k in ('seconds','instructions','cycles')}
for a,c in [('main-region','control'),('control','sbcl-inline'),('main-region','sbcl-inline')]:
 out['ratios'][a+'/'+c]={}
 for k in ('seconds','instructions','cycles'):
  v=[math.log(x[a][k]/x[c][k]) for x in b];s=sorted(statistics.mean(rng.choices(v,k=24)) for _ in range(10000));out['ratios'][a+'/'+c][k]={'ratio':math.exp(statistics.mean(v)),'ci95':[math.exp(s[249]),math.exp(s[9749])]}
pairs=[((x['control']['seconds']-x['sbcl-inline']['seconds'])*1000,(x['control']['seconds']-x['main-region']['seconds'])*1000) for x in b];ds=[];ns=[];fs=[]
for _ in range(10000):
 s=rng.choices(pairs,k=24);den=statistics.mean(x[0] for x in s);num=statistics.mean(x[1] for x in s);ds.append(den);ns.append(num);fs.append(num/den)
ds.sort();ns.sort();fs.sort();out['mean_recovered_ms']={'mean':statistics.mean(x[1] for x in pairs),'ci95':[ns[249],ns[9749]]};out['gap_fraction']={'fraction':statistics.mean(x[1] for x in pairs)/statistics.mean(x[0] for x in pairs),'ci95':[fs[249],fs[9749]] if ds[249]*ds[9749]>0 else None,'denominator_ms':statistics.mean(x[0] for x in pairs),'denominator_ci95_ms':[ds[249],ds[9749]]};print(json.dumps(out,indent=2))

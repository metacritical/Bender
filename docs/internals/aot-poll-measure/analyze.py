#!/usr/bin/env python3
import collections,json,math,random,statistics
from pathlib import Path
D=Path(__file__).resolve().parent;rows=[json.loads(s) for s in (D/'raw.jsonl').read_text().splitlines()];rng=random.Random(20261118);out={}
for w in rows[0]['workloads']:
 d=collections.defaultdict(dict);names=[a['name'] for a in w['arms']]
 for r in rows:
  if r.get('phase')=='timed' and r['workload']==w['name']:d[r['block']][r['arm']]=r
 blocks=[b for _,b in sorted(d.items()) if set(b)==set(names)]; assert len(blocks)==24;z={'blocks':len(blocks),'medians':{a:{k:statistics.median(b[a][k] for b in blocks) for k in ('seconds','instructions','cycles')} for a in names},'ratios':{}}
 for a,b in [('visible','control'),('control','sbcl-inline'),('visible','sbcl-inline')]:
  if a not in names or b not in names:continue
  z['ratios'][a+'/'+b]={}
  for k in ('seconds','instructions','cycles'):
   v=[math.log(x[a][k]/x[b][k]) for x in blocks];boot=sorted(statistics.mean(rng.choices(v,k=24)) for _ in range(10000));z['ratios'][a+'/'+b][k]={'ratio':math.exp(statistics.mean(v)),'ci95':[math.exp(boot[249]),math.exp(boot[9749])]}
 diff=[b['control']['seconds']-b['visible']['seconds'] for b in blocks];boot=sorted(statistics.mean(rng.choices(diff,k=24)) for _ in range(10000));z['recovered_ms']={'mean':statistics.mean(diff)*1000,'ci95':[boot[249]*1000,boot[9749]*1000]}
 if 'sbcl-inline' in names:
  pair=[(b['control']['seconds']-b['sbcl-inline']['seconds'],b['control']['seconds']-b['visible']['seconds']) for b in blocks];v=[];ds=[]
  for _ in range(10000):
   sample=rng.choices(pair,k=24);den=statistics.mean(x[0] for x in sample);ds.append(den);v.append(statistics.mean(x[1] for x in sample)/den)
  v.sort();ds.sort();z['gap_fraction']={'fraction':statistics.mean(x[1] for x in pair)/statistics.mean(x[0] for x in pair),'ci95':[v[249],v[9749]] if ds[249]*ds[9749]>0 else None,'denominator_ms':statistics.mean(x[0] for x in pair)*1000,'denominator_ci95_ms':[ds[249]*1000,ds[9749]*1000]}
 out[w['name']]=z
print(json.dumps(out,indent=2))

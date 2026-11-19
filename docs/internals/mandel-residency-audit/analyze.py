#!/usr/bin/env python3
"""AI-authored paired bootstrap analysis, full-program gap contrasts."""
import json,math,random,statistics,sys
from collections import defaultdict
from pathlib import Path
rows=[json.loads(x) for x in Path(sys.argv[1] if len(sys.argv)>1 else Path(__file__).with_name('raw.jsonl')).read_text().splitlines()];m=rows[0]['manifest'];rng=random.Random(20261118);out={}
for w in m['workloads']:
 names=[a['name'] for a in w['arms']];d=defaultdict(dict)
 for r in rows:
  if r.get('phase')=='timed' and r['workload']==w['name']:d[r['block']][r['arm']]=r
 blocks=[b for _,b in sorted(d.items()) if set(b)==set(names)];n=len(blocks);assert n
 metrics=('seconds','instructions','cycles');o={'blocks':n,'incomplete_blocks':len(d)-n,'expected_blocks':12*len(names),'medians':{a:{k:statistics.median(b[a][k] for b in blocks) for k in metrics} for a in names},'ratios':{},'gap':{}}
 for a,b in [('guard','split'),('resident','split'),('resident','guard'),('split','sbcl-noninline'),('resident','sbcl-noninline'),('sbcl-inline','sbcl-noninline')]:
  if a not in names or b not in names:continue
  vals={}
  for k in metrics:
   v=[math.log(x[a][k]/x[b][k]) for x in blocks];s=sorted(statistics.mean(rng.choices(v,k=n)) for _ in range(10000));vals[k]={'ratio':math.exp(statistics.mean(v)),'ci95':[math.exp(s[249]),math.exp(s[9749])]}
  o['ratios'][a+'/'+b]=vals
 if all(x in names for x in ['split','resident','sbcl-noninline']):
  diffs=[(b['split']['seconds']-b['sbcl-noninline']['seconds'],b['split']['seconds']-b['resident']['seconds']) for b in blocks];den=statistics.mean(x[0] for x in diffs);num=statistics.mean(x[1] for x in diffs);boots=[];denoms=[]
  for _ in range(10000):
   sample=rng.choices(diffs,k=n);ds=statistics.mean(x[0] for x in sample);denoms.append(ds)
   if ds:boots.append(statistics.mean(x[1] for x in sample)/ds)
  denoms.sort();boots.sort();o['gap']={'denominator_seconds':den,'denominator_ci95':[denoms[249],denoms[9749]],'fraction':num/den if den else None,'ci95':[boots[249],boots[9749]] if denoms[249]*denoms[9749]>0 else None,'note':'Undefined interval if bootstrapped denominator crosses zero; ratio of paired mean differences.'}
 out[w['name']]=o
print(json.dumps(out,indent=2))

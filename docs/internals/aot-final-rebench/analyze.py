#!/usr/bin/env python3
import collections,json,math,random,statistics
from pathlib import Path
D=Path(__file__).resolve().parent;rows=[json.loads(s) for s in (D/'raw.jsonl').read_text().splitlines()];m=rows[0]['manifest'];rng=random.Random(20261118);out={}
for name in list(m['cases'])+['cross-mandel']:
 d=collections.defaultdict(dict)
 for r in rows:
  if r.get('phase')=='timed' and r['case']==name:d[r['block']][r['arm']]=r['seconds']
 b=list(d.values());assert len(b)==12;arms=['control','best'] if name!='cross-mandel' else ['best','C','Rust','sbcl-inline'];assert all(set(x)==set(arms) for x in b);o={'medians_seconds':{a:statistics.median(x[a] for x in b) for a in arms},'ratios':{}}
 pairs=[('best','control')] if name!='cross-mandel' else [('best','C'),('best','Rust'),('best','sbcl-inline')]
 for a,c in pairs:
  v=[math.log(x[a]/x[c]) for x in b];s=sorted(statistics.mean(rng.choices(v,k=12)) for _ in range(10000));o['ratios'][a+'/'+c]={'ratio':math.exp(statistics.mean(v)),'ci95':[math.exp(s[249]),math.exp(s[9749])]}
 out[name]=o
print(json.dumps(out,indent=2))

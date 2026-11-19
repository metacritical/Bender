#!/usr/bin/env python3
"""AI-authored paired geometric ratios with deterministic block bootstrap."""
import json,math,random,statistics,sys
from collections import defaultdict
from pathlib import Path
rows=[json.loads(s) for s in Path(sys.argv[1] if len(sys.argv)>1 else Path(__file__).with_name('raw.jsonl')).read_text().splitlines()]; meta=rows[0]; result={}; rng=random.Random(20261118)
for w in meta['manifest']['workloads']:
    names=[a['name'] for a in w['arms']]; d=defaultdict(dict)
    for r in rows:
        if r.get('phase')=='timed' and r['workload']==w['name']:d[r['block']][r['arm']]=r
    blocks=[x for _,x in sorted(d.items()) if set(x)==set(names)]; assert blocks
    metrics=('seconds','instructions','cycles'); out={'blocks':len(blocks),'incomplete_blocks':len(d)-len(blocks),'medians':{n:{m:statistics.median(b[n][m] for b in blocks) for m in metrics} for n in names},'contrasts':{}}
    for a,b in [('split','control'),('guard','split')]:
        if a not in names or b not in names:continue
        data={}
        for m in metrics:
            v=[math.log(x[a][m]/x[b][m]) for x in blocks]; z=sorted(statistics.mean(rng.choices(v,k=len(v))) for _ in range(10000)); data[m]={'ratio':math.exp(statistics.mean(v)),'ci95':[math.exp(z[249]),math.exp(z[9749])]}
        out['contrasts'][a+'/'+b]=data
    result[w['name']]=out
print(json.dumps(result,indent=2))

#!/usr/bin/env python3
import json,statistics,math,random,collections
from pathlib import Path
D=Path(__file__).resolve().parent;m=json.load(open(D/'manifest.json'));rows=[json.loads(s) for s in (D/'raw.jsonl').read_text().splitlines()];rng=random.Random(20261119);out={}
for case,w in m['cases'].items():
 d=collections.defaultdict(dict)
 for x in rows:
  if x.get('case')==case and x.get('phase')=='timed':d[x['block']][x['arm']]=x['seconds']
 b=[v for _,v in sorted(d.items())];assert len(b)==5 and all(set(x)==set(w['arms']) for x in b);res={}
 for arm in w['arms']:
  times=[x[arm] for x in b];v=[math.log(x[arm]/x['best']) for x in b];boot=sorted(statistics.mean(rng.choices(v,k=5)) for _ in range(10000));res[arm]={'median_seconds':statistics.median(times),'block_seconds':times,'ratio':math.exp(statistics.mean(v)),'ci95':[math.exp(boot[249]),math.exp(boot[9749])]}
 out[case]=res
common=set.intersection(*(set(v) for v in out.values()));summary={a:math.exp(statistics.mean(math.log(out[c][a]['ratio']) for c in out)) for a in common};print(json.dumps({'cases':out,'common_five_geomean_ratios':summary,'loads':[x for x in rows if x['phase'] in ('boundary','end')]},indent=2))

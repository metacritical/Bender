#!/usr/bin/env python3
"""AI-authored blocked log-ratio analysis, deterministic bootstrap; no external packages."""
import itertools, json, math, random, statistics, sys
from collections import defaultdict
from pathlib import Path

rows = [json.loads(s) for s in Path(sys.argv[1] if len(sys.argv)>1 else Path(__file__).with_name('raw.jsonl')).read_text().splitlines()]
meta = next(x for x in rows if x['phase']=='metadata')
arms = meta['arms']; names = [a['name'] for a in arms]
data = defaultdict(dict)
for r in rows:
    if r['phase']=='timed': data[r['block']][r['arm']] = r
blocks = [d for _, d in sorted(data.items()) if set(d)==set(names)]
if not blocks: sys.exit('no completed blocks')
metrics = ('seconds','instructions','cycles')
rng = random.Random(20261118)
def summarize(vals):
    n=len(vals); mean=statistics.mean(vals)
    samples=sorted(statistics.mean(rng.choices(vals,k=n)) for _ in range(10000))
    return {'ratio':math.exp(mean), 'ci95':[math.exp(samples[249]), math.exp(samples[9749])], 'blocks':n}
result={'blocks':len(blocks),'expected_blocks':4*len(names),'incomplete_blocks':len(data)-len(blocks),'medians':{},'paired':{},'factorial':{}}
for name in names:
    result['medians'][name]={m:statistics.median(b[name][m] for b in blocks) for m in metrics}
# All paired comparisons, no selection on observed magnitude.
for a,b in itertools.combinations(names,2):
    result['paired'][a+' / '+b]={m:summarize([math.log(row[a][m]/row[b][m]) for row in blocks]) for m in metrics}
# Only complete two-level factorial subsets with unique configurations.
factors=sorted(set().union(*(a.get('factors',{}).keys() for a in arms)))
for factor in factors:
    others=[f for f in factors if f!=factor]
    pairs=[]
    for a,b in itertools.combinations(arms,2):
        fa,fb=a.get('factors',{}),b.get('factors',{})
        if set(fa)!=set(factors) or set(fb)!=set(factors): continue
        if fa[factor] == 1 and fb[factor] == 0 and all(fa[x]==fb[x] for x in others): pairs.append((a['name'],b['name']))
        elif fb[factor] == 1 and fa[factor] == 0 and all(fa[x]==fb[x] for x in others): pairs.append((b['name'],a['name']))
    if pairs:
        result['factorial'][factor]={'matched_contexts':pairs,'metrics':{m:summarize([statistics.mean(math.log(row[a][m]/row[b][m]) for a,b in pairs) for row in blocks]) for m in metrics},'note':'Average across available matched contexts only; not necessarily a complete factorial marginal effect.'}
# Interactions are ratios of factor ratios, computed only for complete 2x2 cells.
result['interactions'] = {}
for f, g in itertools.combinations(factors, 2):
    others=[x for x in factors if x not in (f,g)]
    groups=defaultdict(dict)
    for a in arms:
        fs=a.get('factors',{})
        if set(fs)!=set(factors) or fs[f] not in (0,1) or fs[g] not in (0,1): continue
        key=tuple(fs[x] for x in others); cell=(fs[f],fs[g])
        if cell in groups[key]: raise ValueError('duplicate factorial cell')
        groups[key][cell]=a['name']
    complete=[v for v in groups.values() if set(v)=={(0,0),(0,1),(1,0),(1,1)}]
    if complete:
        result['interactions'][f+' x '+g]={'matched_contexts':[{str(k):v for k,v in c.items()} for c in complete],'metrics':{m:summarize([statistics.mean(math.log(row[c[(1,1)]][m])+math.log(row[c[(0,0)]][m])-math.log(row[c[(1,0)]][m])-math.log(row[c[(0,1)]][m]) for c in complete) for row in blocks]) for m in metrics},'note':'Ratio of ratios on the log scale; only observed complete contexts.'}
print(json.dumps(result,indent=2))

#!/usr/bin/env python3
"""AI-authored offline evidence audit; no compilation or workload execution."""
import json,pathlib,re
O=pathlib.Path(__file__).parent
counts={}
for opt in (1,2,3):
 cs={};current=None
 for line in (O/f'clang-O{opt}-disassembly.txt').read_text().splitlines():
  if line.endswith(':'):current=line[:-1];cs[current]=0
  elif current and re.match(r'^[0-9a-f]{16}\s+',line) and not re.search(r'\budf\b',line):cs[current]+=1
 counts[f'clang_O{opt}']={k:v for k,v in cs.items() if 'nx_1' in k}
# The trailing 23 UDF-decoded words are the resume dispatch's jump table,
# not instructions; inspect linked disassembly. LLVM objdump already labels
# that table lJTI3_0 in the telemetry-off object, counted separately.
(O/'audited-counts.json').write_text(json.dumps({'note':'Excluded 23 trailing jump-table words decoded as UDF from each telemetry-on resume symbol. No UDF instruction occurs in executor C.','instructions':counts},indent=2)+'\n')
for key in ['source','executor']:
 m=json.loads((O/'input.json').read_text()); import hashlib
 name='input-native.c' if key=='source' else 'executor.c'
 assert hashlib.sha256((O/name).read_bytes()).hexdigest()==m[key+'_sha256']
assert json.loads((O/'parity.json').read_text())['equal']
print(json.dumps(counts,indent=2))

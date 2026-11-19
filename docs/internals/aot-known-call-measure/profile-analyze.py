#!/usr/bin/env python3
"""Exclusive first frame only, unresolved and tiny denominator explicit."""
import json,collections,xml.etree.ElementTree as ET
from pathlib import Path
D=Path(__file__).resolve().parent;out={}
transition={'bender_native_known_call_enter','bender_native_call_enter','bender_native_trampoline','native_ret_pop_impl','bender_fiber_funcframe','bender_native_revalidate','native_structure_matches'}
for arm in ('control','known'):
 for t in (1,2):
  r=ET.parse(D/f'{arm}-{t}.xml').getroot();ids={x.get('id'):x for x in r.iter() if x.get('id')};res=lambda e:ids.get(e.get('ref'),e) if e is not None else None;cats=collections.Counter();names=collections.Counter();tls=collections.Counter()
  for row in r.iter('row'):
   st=res(row.find('thread-state'))
   if st is None or st.get('fmt')!='Running':continue
   bt=res(row.find('tagged-backtrace'));fs=[res(x) for x in bt.findall('frame')] if bt is not None else []
   if not fs:cats['unresolved']+=1;continue
   n=fs[0].get('name','?');names[n]+=1
   if n in transition:cat='call_transition'
   elif n=='_tlv_get_addr':cat='tls_ambiguous';tls[fs[1].get('name','?') if len(fs)>1 else '?']+=1
   elif n=='run_vm':cat='vm_dispatch'
   elif n.startswith('nx_'):cat='native_executor_mixed'
   elif n.startswith('0x') or n in ('?','<deduplicated_symbol>'):cat='unresolved'
   else:cat='runtime_startup_other'
   cats[cat]+=1
  out[f'{arm}-{t}']={'running_samples':sum(cats.values()),'categories':dict(cats),'top_names':dict(names),'tls_callers':dict(tls)}
print(json.dumps(out,indent=2))

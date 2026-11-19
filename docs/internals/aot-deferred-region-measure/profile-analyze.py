#!/usr/bin/env python3
import json,collections,xml.etree.ElementTree as ET
from pathlib import Path
D=Path(__file__).resolve().parent;out={}
for arm in ('eager','deferred'):
 for t in (1,2):
  root=ET.parse(D/f'{arm}-{t}.xml').getroot();ids={e.get('id'):e for e in root.iter() if e.get('id')};c=collections.Counter();pcs=collections.Counter()
  def res(e):return ids.get(e.get('ref'),e) if e is not None else None
  for row in root.iter('row'):
   st=res(row.find('thread-state'))
   if st is None or st.get('fmt')!='Running':continue
   bt=res(row.find('tagged-backtrace'));f=res(bt.find('frame')) if bt is not None else None
   if f is None:c['unresolved']+=1;continue
   n=f.get('name','?');addr=int(f.get('addr','0'),16)&~3;bn=res(f.find('binary'));load=int(bn.get('load-addr','0'),16) if bn is not None else 0;pc=addr-load+0x100000000 if load else addr
   if n=='nx_1_pc0':
    pcs[hex(pc)]+=1
    if arm=='eager':cat='poll_seam' if 0x100001de8<=pc<=0x100001e24 else 'pc0_other'
    else:cat='poll_seam' if 0x100001df8<=pc<=0x100001e3c else 'pc0_other'
   elif n=='nx_1_resume':cat='generic_resume'
   elif n=='bender_native_poll':cat='poll_helper'
   elif n=='bender_env_valid':cat='capture_validation'
   elif n=='_tlv_get_addr':cat='tls_ambiguous'
   elif n=='run_vm':cat='vm_outer'
   elif n in ('bender_native_trampoline','native_ret_pop_impl','bender_native_revalidate','native_structure_matches','bender_fiber_funcframe','bender_fiber_ctx_swap'):cat='native_transition'
   elif n.startswith('0x') or n=='?':cat='unresolved'
   else:cat='runtime_system_other'
   c[cat]+=1
  out[f'{arm}-{t}']={'running_samples':sum(c.values()),'categories':dict(c),'top_pc0_pcs':pcs.most_common(15)}
print(json.dumps(out,indent=2))

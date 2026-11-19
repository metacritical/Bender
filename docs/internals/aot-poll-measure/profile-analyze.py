#!/usr/bin/env python3
import xml.etree.ElementTree as ET,json,collections
from pathlib import Path
D=Path(__file__).resolve().parent;out={}
for arm in ('control','visible'):
 for trial in (1,2):
  root=ET.parse(D/f'{arm}-{trial}.xml').getroot();ids={e.get('id'):e for e in root.iter() if e.get('id')};counts=collections.Counter();tls=collections.Counter();pcs=collections.Counter()
  def res(e):return ids.get(e.get('ref'),e) if e is not None else None
  for row in root.iter('row'):
   st=res(row.find('thread-state'))
   if st is None or st.get('fmt')!='Running':continue
   bt=res(row.find('tagged-backtrace'));fs=[res(x) for x in bt.findall('frame')] if bt is not None else []
   if not fs:counts['unresolved']+=1;continue
   f=fs[0];name=f.get('name','?');addr=int(f.get('addr','0'),16)&~3;binary=res(f.find('binary'));load=int(binary.get('load-addr','0'),16) if binary is not None else 0;pc=addr-load+0x100000000 if load else addr
   if name=='nx_1_pc0':
    pcs[hex(pc)]+=1
    if arm=='control':
     cat='numerical' if 0x100001d68<=pc<=0x100001da4 else 'mixed_capture_guard_publication' if 0x100001cb4<=pc<=0x100001d64 else 'poll_seam_publication' if 0x100001da8<=pc<=0x100001df4 else 'pc0_other'
    else:
     cat='numerical' if 0x100001dbc<=pc<=0x100001df4 else 'mixed_capture_guard_publication' if 0x100001d04<=pc<=0x100001db8 else 'inline_poll_and_publication' if 0x100001df8<=pc<=0x100001e64 else 'pc0_other'
   elif name=='nx_1_resume':cat='generic_resume'
   elif name=='bender_native_poll':cat='poll_helper'
   elif name=='bender_env_valid':cat='capture_validation'
   elif name=='_tlv_get_addr':cat='tls';tls[fs[1].get('name','?') if len(fs)>1 else '?']+=1
   elif name=='run_vm':cat='vm_outer_dispatch'
   elif name in ('bender_native_trampoline','native_ret_pop_impl','bender_native_revalidate','native_structure_matches','bender_fiber_funcframe','bender_fiber_ctx_swap'):cat='call_transition'
   else:cat='runtime_system_other'
   counts[cat]+=1
  out[f'{arm}-{trial}']={'running_samples':sum(counts.values()),'categories':dict(counts),'tls_callers':dict(tls),'pc0_pcs':pcs.most_common(20)}
print(json.dumps(out,indent=2))

#!/usr/bin/env python3
"""AI-authored exclusive running-frame counts; resolve ASLR and helper callers."""
import collections,json,xml.etree.ElementTree as ET
from pathlib import Path
D=Path(__file__).resolve().parent;out={}
for arm in ('bender','sbcl'):
 for trial in ('checked','checked2'):
  root=ET.parse(D/f'{arm}-{trial}-cpu.xml').getroot();ids={e.get('id'):e for e in root.iter() if e.get('id')};counts=collections.Counter();vm=collections.Counter();tls=collections.Counter();total=0
  def resolve(e):return ids.get(e.get('ref'),e) if e is not None else None
  for row in root.iter('row'):
   st=resolve(row.find('thread-state'))
   if st is None or st.get('fmt')!='Running':continue
   total+=1;bt=resolve(row.find('tagged-backtrace'));frames=[resolve(f) for f in bt.findall('frame')] if bt is not None else []
   if not frames:counts['unresolved']+=1;continue
   f=frames[0];name=f.get('name','?');addr=int(f.get('addr','0'),16)&~3;bn=resolve(f.find('binary'));load=int(bn.get('load-addr','0'),16) if bn is not None else 0;pc=addr-load+0x100000000 if load else addr;cat='unresolved'
   if arm=='bender':
    if name=='nx_1_pc0':
     if 0x100001d68<=pc<=0x100001da4:cat='pc0_numerical_escape'
     elif 0x100001cb4<=pc<=0x100001d64:cat='pc0_mixed_capture_guard_publication'
     elif 0x100001da8<=pc<=0x100001df4:cat='pc0_poll_seam_and_publication'
     else:cat='pc0_other'
    elif name=='nx_1_resume':cat='generic_resume'
    elif name=='bender_native_poll':cat='poll_helper'
    elif name=='bender_env_valid':cat='capture_validation_helper'
    elif name=='_tlv_get_addr':
     caller=frames[1].get('name','?') if len(frames)>1 else '?';tls[caller]+=1;cat='tls_helper'
    elif name in ('bender_native_trampoline','native_ret_pop_impl','bender_native_revalidate','native_structure_matches','bender_fiber_funcframe','bender_fiber_ctx_swap'):cat='native_call_transition'
    elif name=='run_vm':cat='vm_dispatch_outer';vm[hex(pc)]+=1
    elif name!='?':cat='runtime_system_other'
   else:
    # Same FASL disassembly came from another process, mapping is tentative.
    if 0x80053c05ec<=pc<=0x80053c062c:cat='tentative_inline_recurrence'
    elif 0x80053c0210<=pc<0x80053c09a4:cat='tentative_game_main_other'
    elif not name.startswith('0x') and name!='?':cat='runtime_system_other'
   counts[cat]+=1
  out[arm+'-'+trial]={'running_samples':total,'categories':dict(counts),'run_vm_pcs':vm.most_common(),'tls_immediate_callers':tls.most_common()}
print(json.dumps(out,indent=2))

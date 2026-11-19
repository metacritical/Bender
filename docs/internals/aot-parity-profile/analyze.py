#!/usr/bin/env python3
"""AI-authored exclusive first-frame CPU attribution; xctrace address +1 normalized."""
import xml.etree.ElementTree as E,collections,json
from pathlib import Path
D=Path(__file__).resolve().parent;out={}
for arm in ['bender','sbcl']:
 root=E.parse(D/(arm+'-checked-cpu.xml')).getroot();ids={e.get('id'):e for e in root.iter() if e.get('id')}; counts=collections.Counter(); details=collections.Counter();total=0
 def resolve(x): return ids.get(x.get('ref'),x) if x is not None else None
 for row in root.iter('row'):
  state=resolve(row.find('thread-state'))
  if state is None or state.get('fmt')!='Running':continue
  total+=1; bt=resolve(row.find('tagged-backtrace')); frames=[resolve(x) for x in bt.findall('frame')] if bt is not None else [];fr=frames[0] if frames else None
  if fr is None:counts['unresolved']+=1;continue
  name=fr.get('name','?');addr=int(fr.get('addr','0'),16)&~3; binary=resolve(fr.find('binary'));load=int(binary.get('load-addr','0'),16) if binary is not None else 0
  cat='unresolved'
  if arm=='bender':
   if name=='nx_1_pc0':
    off=addr-load+0x100000000
    if 0x100001d68<=off<=0x100001da4:cat='pc0_numerical_and_escape'
    elif 0x100001cb4<=off<=0x100001d64:cat='pc0_capture_guards_publication'
    elif 0x100001da8<=off<=0x100001df4:cat='pc0_poll_seam_publication'
    else:cat='pc0_other'
   elif name=='nx_1_resume':cat='generic_resume'
   elif name=='bender_native_poll':cat='poll_helper'
   elif name=='bender_env_valid':cat='capture_validation_helper'
   elif name=='_tlv_get_addr':cat='tls_helper_ambiguous'
   elif name in ('bender_native_trampoline','native_ret_pop_impl','bender_native_revalidate','native_structure_matches','bender_fiber_funcframe','bender_fiber_ctx_swap'):cat='native_call_return_and_transition'
   elif name=='run_vm':cat='vm_dispatch_outer'
   elif name!='?':cat='runtime_system_other'
  else:
   # SBCL caller GAME-MAIN is separately disassembled at stable address in this exact FASL/core.
   if 0x80053c05ec<=addr<=0x80053c062c:cat='inline_recurrence_backedge'
   elif 0x80053c01c0<=addr<0x80053c0a00:cat='game_main_other_unconfirmed'
   elif not name.startswith('0x') and name!='?':cat='runtime_system_other'
  counts[cat]+=1;details[(cat,name,hex(addr))]+=1
 out[arm]={'running_top_samples':total,'categories':dict(counts),'top':[[*k,v] for k,v in details.most_common(30)]}
print(json.dumps(out,indent=2))

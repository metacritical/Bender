#!/usr/bin/env python3
import collections,json,xml.etree.ElementTree as E
from pathlib import Path
D=Path(__file__).resolve().parent;out={};transition={'bender_native_trampoline','native_ret_pop_impl','bender_fiber_funcframe','bender_fiber_ctx_swap','bender_native_revalidate','native_structure_matches','bender_native_known_call_enter','bender_native_call_enter','bender_native_ret_pop_deferred'}
for arm in ('control','main-region'):
 for i in (1,2):
  root=E.parse(D/f'{arm}-{i}.xml').getroot();ids={e.get('id'):e for e in root.iter() if e.get('id')};res=lambda e:ids.get(e.get('ref'),e) if e is not None else None;c=collections.Counter();names=collections.Counter();tls=collections.Counter()
  for row in root.iter('row'):
   state=res(row.find('thread-state'))
   if state is None or state.get('fmt')!='Running':continue
   bt=res(row.find('tagged-backtrace'));fs=[res(x) for x in bt.findall('frame')] if bt is not None else []
   if not fs:c['unresolved']+=1;continue
   n=fs[0].get('name','?');names[n]+=1
   if n=='run_vm':cat='vm_outer_dispatch'
   elif n in transition:cat='native_call_transition'
   elif n=='nx_2':cat='main_executor_mixed'
   elif n=='nx_1_pc0':cat='recurrence_pc0_mixed'
   elif n=='nx_1_resume':cat='recurrence_generic_resume'
   elif n=='bender_native_poll':cat='poll_helper'
   elif n=='bender_env_valid':cat='capture_validation'
   elif n=='_tlv_get_addr':cat='tls_ambiguous';tls[fs[1].get('name','?') if len(fs)>1 else '?']+=1
   elif n.startswith('0x') or n in ('?','<deduplicated_symbol>'):cat='unresolved'
   else:cat='runtime_system_other'
   c[cat]+=1
  out[f'{arm}-{i}']={'running_samples':sum(c.values()),'categories':dict(c),'names':dict(names),'tls_immediate_callers':dict(tls)}
print(json.dumps(out,indent=2))

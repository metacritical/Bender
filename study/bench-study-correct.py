#!/usr/bin/env python3
"""AI-authored pretrial exact-bit and activation gates, not timing trials."""
import argparse
import json
import os
from pathlib import Path
import signal
import struct
import subprocess

p=argparse.ArgumentParser()
p.add_argument('root',type=Path)
p.add_argument('fasl',type=Path)
a=p.parse_args()
r=a.root.resolve();out=r/'correctness';out.mkdir(exist_ok=True)
inputs=json.loads(Path('docs/internals/bender-sbcl-study-inputs.json').read_text())
source=Path('test/bench-study-kernels.ben').resolve()
sbcl='/opt/homebrew/bin/sbcl'
env={k:v for k,v in os.environ.items() if not k.startswith(('BENDER_','SBCL_','STUDY_')) and k not in ('N','SCALE','REPS')}
env.update(BENDER_NO_PROFILE='1',BENDER_NATIVE_S1A='1',BENDER_NATIVE_S1B='1',BENDER_NATIVE_S3LITE='1',BENDER_NATIVE_S4='7')

def child(command,path,extra=None):
    e={**env,**(extra or {})}
    p=subprocess.Popen(command,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,start_new_session=True,env=e)
    timeout=False
    try:s,t=p.communicate(timeout=120)
    except subprocess.TimeoutExpired:
        timeout=True;os.killpg(p.pid,signal.SIGKILL);s,t=p.communicate()
    path.with_suffix('.stdout').write_text(s);path.with_suffix('.stderr').write_text(t)
    path.with_suffix('.status').write_text('timeout' if timeout else str(p.returncode))
    if timeout or p.returncode:raise RuntimeError(str(path)+' failed, no retry')
    return json.loads(s)

def lisp_main(case,reps,path):
    return child([sbcl,'--noinform','--no-sysinit','--no-userinit','--non-interactive','--load',str(a.fasl.resolve()),'--eval','(bench-study-sbcl:main)'],path,{'STUDY_CASE':case['name'],'N':str(case['n']),'SCALE':str(case['scale']),'REPS':str(reps)})

verified=[]
for case in inputs['cases']:
    name=case['name'];args=[str(case['n']),str(case['scale']),str(case['repetitions']),str(source)]
    prior=out/(name+'-native.json')
    # A parent first-registration probe may already be preserved. Never silently overwrite it.
    if prior.exists():nat=json.loads(prior.read_text())
    else:nat=child([str(r/'bender-fixed/study-bender-activation'),name,'native',*args],out/(name+'-activation'))
    one=lisp_main(case,1,out/(name+'-sbcl-one'))
    full=lisp_main(case,case['repetitions'],out/(name+'-sbcl-full'))
    if nat['result_bits'].lower()!=one['checksum_bits'].lower() or nat['checksum_bits'].lower()!=full['checksum_bits'].lower():
        raise RuntimeError(name+' cross-language bit mismatch; case not approved')
    if not all(x==nat['result_bits'] for x in nat['call_bits']):raise RuntimeError('per-call mismatch')
    verified.append({**case,'result_bits':nat['result_bits'],'checksum_bits':nat['checksum_bits'],'activation':nat})
    (out/'verified-cases.json').write_text(json.dumps(verified,indent=2)+'\n')
    print(name,'exact-bit gates passed',flush=True)

points=[]
for i,(cr,ci) in enumerate(inputs['mandel_points']):
    row=child([str(r/'bender-fixed/study-bender-activation'),'study-mandel-iter','native',str(cr),str(ci),'1',str(source)],out/f'point-{i:02d}-bender')
    points.append({'cr':cr,'ci':ci,'cr_bits':struct.pack('>d',cr).hex(),'ci_bits':struct.pack('>d',ci).hex(),'bender_bits':row['result_bits']})
literals=' '.join(f'({cr:.17e} {ci:.17e})'.replace('e','d') for cr,ci in inputs['mandel_points'])
form="(progn (format t \"[\") (loop for (cr ci) in '("+literals+") for j from 0 do (when (> j 0) (format t \",\")) (format t \"\\\"~(~16,'0x~)\\\"\" (ldb (byte 64 0) (sb-kernel:double-float-bits (bench-study-sbcl:study-mandel-iter cr ci))))) (format t \"]~%\"))"
sbits=child([sbcl,'--noinform','--no-sysinit','--no-userinit','--non-interactive','--load',str(a.fasl.resolve()),'--eval',form],out/'points-sbcl')
for p,b in zip(points,sbits):
    p['sbcl_bits']=b
    if p['bender_bits']!=b:raise RuntimeError('Mandel point mismatch')
(out/'point-gate.json').write_text(json.dumps(points,indent=2)+'\n')
print('all six cases and fixed ten Mandel points passed')

#!/usr/bin/env python3
"""AI-authored no-clock matched reduction cohort with activation probes."""
from pathlib import Path
import hashlib,json,os,re,subprocess,tempfile
ROOT=Path(__file__).resolve().parents[2]
def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def main():
 out=ROOT/'docs/internals/aot-accumulation-evidence';out.mkdir(exist_ok=True);r=Path(tempfile.mkdtemp(prefix='aot-accumulation-',dir='/tmp'));print(r,flush=True)
 headers=r/'runtime-headers';headers.mkdir()
 for directory in ['src/include','src/core','src/conf']:
  for path in subprocess.check_output(['git','ls-tree','-r','--name-only','HEAD',directory],text=True).splitlines():
   if path.endswith('.h'):(headers/Path(path).name).write_bytes(subprocess.check_output(['git','show','HEAD:'+path]))
 env=dict(os.environ,BENDER_NO_PROFILE='1',BENDER_NATIVE_PC0_ENTRY='1',BENDER_NATIVE_REGION_ARG_BOUND='2');runtime=ROOT/'build/libbender.a'
 m={'schema':1,'authorship':'AI-authored','scratch':str(r),'cleared_for_timing':False,'frozen':False,'n':100000,'reps':32,'runtime_sha256':sha(runtime),'arms':[]}
 def run(args,log):
  p=subprocess.run(list(map(str,args)),env=env,capture_output=True);Path(log).write_bytes(p.stdout+p.stderr);assert not p.returncode,(args,log);return p
 for mode in ['generic','resident']:
  d=r/mode;d.mkdir();env['BENDER_NATIVE_REGION_PROOF']='off' if mode=='generic' else 'resident'
  run([ROOT/'build/bender','test/native-accumulation-emit.ben',d/'native.c',900],d/'emit.log')
  cmd=['/usr/bin/clang','-O3','-g','-ffp-contract=off','-fno-fast-math','-I'+str(headers),'-DBENDER_NATIVE_EXECUTORS',f'-DACC_NATIVE_C="{d}/native.c"','test/native-accumulation-workload.c',runtime,'-lm','-lpthread','-ldl','-o',d/'workload']
  run(cmd,d/'build.log');probe_cmd=cmd.copy();probe_cmd.insert(1,'-DACC_PROBE');probe_cmd[-1]=d/'activation';run(probe_cmd,d/'probe-build.log')
  checks=[]
  for extra in [0,1]:
   args=[ROOT/'test/fixtures/native-scalar-loop.ben',100000,32,extra];a=run([d/'workload',*args],d/f'parity-{extra}.log');b=run([d/'activation',*args],d/f'activation-{extra}.log');assert a.stdout==b.stdout
   counts=re.search(rb'ACC_ACTIVATION pc0=(\d+) resumes=(\d+) region=(\d+)',b.stderr);assert counts
   values=list(map(int,counts.groups()));assert values==[32,0,3200032 if mode=='resident' else 0]
   if mode=='generic':(r/f'oracle-{extra}.stdout').write_bytes(a.stdout)
   else:assert a.stdout==(r/f'oracle-{extra}.stdout').read_bytes()
   checks.append({'extra':extra,'argv':list(map(str,args)),'stdout_sha256':hashlib.sha256(a.stdout).hexdigest(),'activation':{'pc0':values[0],'resumes':values[1],'region_visits':values[2]}})
  run(['/usr/bin/otool','-tvV',d/'workload'],d/'linked.asm')
  m['arms'].append({'name':mode,'path':str(d/'workload'),'sha256':sha(d/'workload'),'native_c':str(d/'native.c'),'native_sha256':sha(d/'native.c'),'probe_binary':str(d/'activation'),'probe_sha256':sha(d/'activation'),'probe_timing_eligible':False,'build_command':list(map(str,cmd)),'checks':checks,'assembly':str(d/'linked.asm')});print(mode,'parity+activation green',flush=True)
 m['frozen']=True;m['source_hashes']={p:sha(ROOT/p) for p in ['tools/native-region-accumulate.ben','tools/native-region-proof.ben','tools/native-region-emit.ben','test/native-accumulation-workload.c']};(out/'manifest.json').write_text(json.dumps(m,indent=2)+'\n');print('FROZEN',r,flush=True)
if __name__=='__main__':main()

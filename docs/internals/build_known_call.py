#!/usr/bin/env python3
"""AI-authored matched known-call cohort; no clocks/timing, private ABI off."""
import hashlib,json,os,re,subprocess,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
OUT=Path(__file__).resolve().parent/'aot-known-call-cohort'
def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def command(args,env,log):
 p=subprocess.run(list(map(str,args)),env=env,capture_output=True);Path(log).write_bytes(p.stdout+p.stderr);assert p.returncode==0,(args,log);return p

def main():
 scratch=Path(tempfile.mkdtemp(prefix='aot-known-call-',dir='/tmp'));print(scratch,flush=True)
 env={k:v for k,v in os.environ.items() if not k.startswith('BENDER_')}
 env.update(BENDER_NO_PROFILE='1',BENDER_NATIVE_EXECUTORS='1',BENDER_NATIVE_PRIVATE_CALLS='0',BENDER_NATIVE_S1A='0',BENDER_NATIVE_S4='0',BENDER_EXECUTOR_LEAF_MIN_CALLS='0',BENDER_EXECUTOR_EDGE_MIN_CALLS='inf',LC_ALL='C',XDG_CACHE_HOME=str(scratch/'cache'))
 source=ROOT/'test/fixtures/native-call-residual.ben';runtime=ROOT/'build/libbender.a'
 manifest={'schema':1,'authorship':'AI-authored','frozen':False,'cleared_for_timing':False,'scratch':str(scratch),'source':str(source),'source_sha256':sha(source),'runtime_sha256':sha(runtime),'settings':env,'n':4096,'reps':32,'arms':[],'registration':'normal leaf selector threshold0; no profile/private producer; explicit normal source descriptor registration'}
 # Baseline emission/run FIRST; require zero known/continuation at target work.
 for arm in ['control','known']:
  directory=scratch/arm;directory.mkdir();setting=dict(env,BENDER_NATIVE_KNOWN_CALL=str(int(arm=='known')))
  emit=[ROOT/'build/bender',ROOT/'tools/callgraph.ben',source,'--emit-native-lib',directory/'generated']
  command(emit,setting,directory/'emit.log');native=directory/'generated/native.c'
  assert not (directory/'generated/native-continuations.txt').read_text().strip()
  binary=directory/'workload'
  cc=['/usr/bin/clang','-O3','-g','-fwrapv','-ffp-contract=off','-fno-fast-math','-DBENDER_NATIVE_EXECUTORS','-Isrc/include','-Isrc/conf','-Isrc/core',f'-DKNOWN_NATIVE_C="{native}"',ROOT/'test/native-known-call-workload.c',runtime,'-lm','-lpthread','-ldl','-o',binary]
  command(cc,setting,directory/'build.log')
  checks=[]
  for n,reps in [(1,1),(100,4),(4096,32)]:
   p=command([binary,source,n,reps],setting,directory/f'parity-{n}-{reps}.log')
   work=re.search(rb'known-call-work known=(\d+) interpreted=(\d+) continuations=(\d+) expected=(\d+)',p.stderr);assert work
   known,calls,cont,expected=map(int,work.groups());assert known==(expected if arm=='known' else 0);assert calls==(0 if arm=='known' else expected);assert cont==known
   checks.append({'n':n,'reps':reps,'stdout_sha256':hashlib.sha256(p.stdout).hexdigest(),'stdout':p.stdout.decode(),'known':known,'interpreted':calls,'continuations':cont})
  assembly=command(['/usr/bin/otool','-tvV',binary],setting,directory/'linked.asm').stdout.decode()
  symbols=command(['/usr/bin/nm','-an',binary],setting,directory/'symbols.txt').stdout.decode()
  manifest['arms'].append({'name':arm,'path':str(binary),'argv':[str(source),'4096','32'],'sha256':sha(binary),'binary_bytes':binary.stat().st_size,'native_c':str(native),'native_sha256':sha(native),'build_command':list(map(str,cc)),'emit_command':list(map(str,emit)),'checks':checks,'assembly':str(directory/'linked.asm'),'known_gate_linked':'_bender_native_known_call_enter:' in assembly})
  print(arm,'baseline zero verified' if arm=='control' else '131072 known transitions verified',flush=True)
 assert manifest['arms'][0]['checks'][-1]['stdout_sha256']==manifest['arms'][1]['checks'][-1]['stdout_sha256']
 manifest['frozen']=True;OUT.mkdir(exist_ok=True);(OUT/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n');(scratch/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n');print('FROZEN',scratch,flush=True)
if __name__=='__main__':main()

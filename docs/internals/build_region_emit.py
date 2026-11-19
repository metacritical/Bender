#!/usr/bin/env python3
"""AI-authored full-output/linked certificate integration evidence, no timings."""
import hashlib,json,os,re,subprocess,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
OUT=Path(__file__).resolve().parent/'aot-region-emit-evidence'
def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def run(args,env,log):
 p=subprocess.run(list(map(str,args)),env=env,capture_output=True);Path(log).write_bytes(p.stdout+p.stderr);assert p.returncode==0,(args,log);return p

def main():
 scratch=Path(tempfile.mkdtemp(prefix='aot-region-emit-',dir='/tmp'));print(scratch,flush=True)
 env=dict(os.environ,BENDER_NO_PROFILE='1',BENDER_NATIVE_EXECUTORS='1',BENDER_NATIVE_PC0_ENTRY='1',BENDER_NATIVE_SCALAR_LOOP='0',BENDER_NATIVE_NUMERIC_LOOP='0',XDG_CACHE_HOME=str(scratch/'cache'))
 source=ROOT/'bench/benchmarksgame/mandelbrot.ben';runtime=ROOT/'build/libbender.a'
 metadata={'schema':1,'authorship':'AI-authored','scratch':str(scratch),'frozen':False,'cleared_for_timing':False,'arms':[],'runtime_sha256':sha(runtime),'source_sha256':sha(source)}
 for arm in ['hand','proof-guard','proof-resident','proof-wide']:
  directory=scratch/arm;directory.mkdir();binary=directory/'image'
  setting=dict(env,BENDER_NATIVE_MANDEL_REGION='resident' if arm=='hand' else 'off',BENDER_NATIVE_REGION_PROOF='off' if arm=='hand' else 'guard' if arm=='proof-guard' else 'resident')
  if arm!='proof-wide':setting['BENDER_NATIVE_REGION_ARG_BOUND']='2'
  else:setting.pop('BENDER_NATIVE_REGION_ARG_BOUND',None)
  run([ROOT/'build/bender','--aot',source,'--native','--no-auto-pgo','-o',binary],setting,directory/'build.log')
  native=directory/'image-native/native.c';image=directory/'image.c'
  if arm=='hand':shared=image
  cc=['/usr/bin/clang','-O3','-fwrapv','-ffp-contract=off','-fno-fast-math','-w','-DBENDER_AOT_NATIVE_INIT','-I',ROOT/'build','-I',ROOT/'src/include',shared,native,runtime,'-lm','-lpthread','-o',binary]
  run(cc,setting,directory/'matched-link.log')
  outputs=[]
  for n in [200,1600]:
   p=run([binary,n],setting,directory/f'parity-{n}.log');h=hashlib.sha256(p.stdout).hexdigest()
   if arm=='hand':(scratch/f'oracle-{n}.stdout').write_bytes(p.stdout)
   else:assert p.stdout==(scratch/f'oracle-{n}.stdout').read_bytes()
   if n==200:assert p.stdout==(ROOT/'bench/benchmarksgame/expected/mandelbrot.200.out').read_bytes()
   outputs.append({'n':n,'sha256':h,'bytes':len(p.stdout)})
  asm=run(['/usr/bin/otool','-tvV',binary],setting,directory/'linked.asm').stdout.decode()
  body=re.search(r'_nx_1_pc0:\n(.*?)(?=\n_[^\n]+:\n)',asm,re.S)[1];(directory/'pc0.asm').write_text(body)
  metadata['arms'].append({'arm':arm,'path':str(binary),'sha256':sha(binary),'native_c':str(native),'native_sha256':sha(native),'guard_sites':native.read_text().count('/* BENDER_REGION_GUARD '),'fp_gate_linked':'_fegetround' in body,'poll_calls':body.count('_bender_native_poll'),'assembly':str(directory/'linked.asm'),'outputs':outputs,'link_command':list(map(str,cc))})
  print(arm,'outputs+linked OK',flush=True)
 metadata['frozen']=True;metadata['hashes']={p:sha(ROOT/p) for p in ['tools/native-region-emit.ben','tools/native-pc0-entry.ben','tools/native-region-proof.ben']};OUT.mkdir(exist_ok=True);(OUT/'manifest.json').write_text(json.dumps(metadata,indent=2)+'\n');print('FROZEN',scratch,flush=True)
if __name__=='__main__':main()

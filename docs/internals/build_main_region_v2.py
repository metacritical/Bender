#!/usr/bin/env python3
"""AI-authored full-output/linked certificate integration evidence, no timings."""
import hashlib,json,os,re,subprocess,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
OUT=Path(__file__).resolve().parent/'aot-main-region-v2-evidence'
def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def run(args,env,log):
 p=subprocess.run(list(map(str,args)),env=env,capture_output=True);Path(log).write_bytes(p.stdout+p.stderr);assert p.returncode==0,(args,log);return p

def main():
 scratch=Path(tempfile.mkdtemp(prefix='aot-main-region-v2-',dir='/tmp'));print(scratch,flush=True)
 env=dict(os.environ,BENDER_NO_PROFILE='1',BENDER_NATIVE_EXECUTORS='1',BENDER_NATIVE_PC0_ENTRY='1',BENDER_NATIVE_SCALAR_LOOP='0',BENDER_NATIVE_NUMERIC_LOOP='0',XDG_CACHE_HOME=str(scratch/'cache'))
 source=ROOT/'bench/benchmarksgame/mandelbrot.ben';runtime=ROOT/'build/libbender.a'
 metadata={'schema':1,'authorship':'AI-authored','scratch':str(scratch),'frozen':False,'cleared_for_timing':False,'arms':[],'runtime_sha256':sha(runtime),'source_sha256':sha(source)}
 for arm in ['v1','div-only','cfun-only','both']:
  directory=scratch/arm;directory.mkdir();binary=directory/'image'
  setting=dict(env,BENDER_NATIVE_MANDEL_REGION='off',BENDER_NATIVE_REGION_PROOF='resident',BENDER_NATIVE_REGION_ARG_BOUND='2',BENDER_NATIVE_MAIN_REGION='1',BENDER_NATIVE_MAIN_DIV='1' if arm in ['div-only','both'] else '0',BENDER_NATIVE_MAIN_CFUN='1' if arm in ['cfun-only','both'] else '0')
  run([ROOT/'build/bender','--aot',source,'--native','--no-auto-pgo','-o',binary],setting,directory/'build.log')
  native=directory/'image-native/native.c';image=directory/'image.c'
  if arm=='v1':shared=image
  cc=['/usr/bin/clang','-O3','-fwrapv','-ffp-contract=off','-fno-fast-math','-w','-DBENDER_AOT_NATIVE_INIT','-I',ROOT/'build','-I',ROOT/'src/include',shared,native,runtime,'-lm','-lpthread','-o',binary]
  run(cc,setting,directory/'matched-link.log')
  outputs=[]
  for n in [200,1600]:
   p=run([binary,n],setting,directory/f'parity-{n}.log');h=hashlib.sha256(p.stdout).hexdigest()
   if arm=='v1':(scratch/f'oracle-{n}.stdout').write_bytes(p.stdout)
   else:assert p.stdout==(scratch/f'oracle-{n}.stdout').read_bytes()
   if n==200:assert p.stdout==(ROOT/'bench/benchmarksgame/expected/mandelbrot.200.out').read_bytes()
   outputs.append({'n':n,'sha256':h,'bytes':len(p.stdout)})
  asm=run(['/usr/bin/otool','-tvV',binary],setting,directory/'linked.asm').stdout.decode()
  body=re.search(r'_nx_1_pc0:\n(.*?)(?=\n_[^\n]+:\n)',asm,re.S)[1];(directory/'pc0.asm').write_text(body)
  metadata['arms'].append({'arm':arm,'path':str(binary),'sha256':sha(binary),'native_c':str(native),'native_sha256':sha(native),'guard_sites':native.read_text().count('/* BENDER_REGION_GUARD '),'fp_gate_linked':'_fegetround' in body,'poll_calls':body.count('_bender_native_poll'),'assembly':str(directory/'linked.asm'),'outputs':outputs,'link_command':list(map(str,cc))})
  probe_c=directory/'activation.c';probe=directory/'activation'
  probe_c.write_text("#include <bender-native-cfun.h>\nstatic unsigned long long entries[128],pc0,resumes,visits;\n#define BENDER_NATIVE_MAIN_ENTRY_HOOK(P) (++entries[P])\n#define BENDER_NATIVE_PC0_HOOK() (++pc0)\n#define BENDER_NATIVE_RESUME_HOOK() (++resumes)\n#define BENDER_NATIVE_MANDEL_HOOK() (++visits)\n"+native.read_text()+"\nstatic void report(void){fprintf(stderr,\"MAIN_ACTIVATION known=%llu pc0=%llu resumes=%llu visits=%llu\\n\",(unsigned long long)bender_native_stat(BENDER_NATIVE_STAT_KNOWN_CALLS),pc0,resumes,visits);for(int r=0;r<BENDER_NATIVE_REASON_COUNT;r++)fprintf(stderr,\"REASON r=%d count=%llu\\n\",r,(unsigned long long)bender_native_reason_stat(r));for(int i=0;i<128;i++)if(entries[i])fprintf(stderr,\"MAIN_ENTRY pc=%d count=%llu\\n\",i,entries[i]);}\n__attribute__((constructor)) static void setup(void){atexit(report); }\n")
  probe_cmd=cc.copy();probe_cmd[probe_cmd.index(native)]=probe_c;probe_cmd[-1]=probe
  run(probe_cmd,setting,directory/'activation-build.log')
  p=run([probe,1600],setting,directory/'activation.log');assert hashlib.sha256(p.stdout).hexdigest()==outputs[-1]['sha256']
  counts=re.search(rb'MAIN_ACTIVATION known=(\d+) pc0=(\d+) resumes=(\d+) visits=(\d+)',p.stderr);assert counts
  known,pc0,resumes,visits=map(int,counts.groups());assert known==2560000
  entries={int(k):int(v) for k,v in re.findall(rb'MAIN_ENTRY pc=(\d+) count=(\d+)',p.stderr)}
  assert entries.get(40,0)>=1600
  # An interrupt resumed at CALL may skip directly to its successor; generic
  # capture at51 can in turn hand off at52. Record both rather than invent
  # a claim that every result reaches the same executor entry PC.
  assert entries.get(51,0)+entries.get(52,0)==2560000
  reasons={int(k):int(v) for k,v in re.findall(rb'REASON r=(\d+) count=(\d+)',p.stderr)}
  metadata['arms'][-1]['activation']={'n':1600,'known_calls_stat18':known,'pc0':pc0,'resumes':resumes,'region_visits':visits,'main_entries_by_original_pc':entries,'reason_counts':reasons,'probe_binary':str(probe),'probe_sha256':sha(probe),'probe_c':str(probe_c),'command':list(map(str,probe_cmd)),'log':str(directory/'activation.log'),'timing_eligible':False}
  print(arm,'outputs+linked+activation OK',flush=True)
 metadata['frozen']=True;metadata['hashes']={p:sha(ROOT/p) for p in ['tools/native-region-emit.ben','tools/native-pc0-entry.ben','tools/native-region-proof.ben']};OUT.mkdir(exist_ok=True);(OUT/'manifest.json').write_text(json.dumps(metadata,indent=2)+'\n');print('FROZEN',scratch,flush=True)
if __name__=='__main__':main()

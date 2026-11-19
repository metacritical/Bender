#!/usr/bin/env python3
"""AI-authored build, exact small oracle and same-program perf parity."""
import hashlib,json,os,subprocess,tempfile,sys
from pathlib import Path
ROOT=Path.cwd();D=ROOT/'docs/internals/aot-final-rebench';B=ROOT/'build/bender';SRC=ROOT/'bench/benchmarksgame';scratch=Path(tempfile.mkdtemp(prefix='aot-final-',dir='/tmp'));print('scratch',scratch,flush=True)
cases={'fasta':(1000,700000,'fasta.1000.out'),'binary-trees':(10,16,'binary-trees.10.out'),'mandelbrot':(200,1600,'mandelbrot.200.out'),'revcomp':(None,None,'revcomp.1000.out'),'k-nucleotide':(None,None,'knucleotide.1000.out'),'regex-redux':(None,None,'regexredux.1000.out'),'nbody':(1000,5000000,'nbody.1000.out'),'spectralnorm':(100,2000,'spectralnorm.100.out'),'fannkuch':(7,10,'fannkuch.7.out')}
sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest();env={k:v for k,v in os.environ.items() if not k.startswith(('BENDER_','DYLD_','SBCL_'))};env.update(BENDER_NO_PROFILE='1',LC_ALL='C',BENDER_TOOLS=str(ROOT/'tools'),BENDER_NATIVE_EXECUTORS='1',CC='/usr/bin/clang',XDG_CACHE_HOME=str(scratch/'cache'))
def run(cmd,env,inp=None):
 with (open(inp,'rb') if inp else open('/dev/null','rb')) as f:return subprocess.run(list(map(str,cmd)),env=env,stdin=f,capture_output=True,timeout=240)
fp=run([B,SRC/'fasta.ben','400000'],env);assert fp.returncode==0;(scratch/'input.fa').write_bytes(fp.stdout)
m={'scratch':str(scratch),'frozen':False,'builder':str(B),'builder_sha256':sha(B),'runtime_sha256':sha(ROOT/'build/libbender.a'),'input_path':str(scratch/'input.fa'),'input_sha256':sha(scratch/'input.fa'),'cases':{}}
for name,(small,n,gold) in cases.items():
 w={'small':small,'n':n,'source':str(SRC/(name+'.ben')),'source_sha256':sha(SRC/(name+'.ben')),'gold_sha256':sha(SRC/'expected'/gold),'arms':{}}
 for mode in ('control','best'):
  dst=scratch/name/mode/'image';dst.parent.mkdir(parents=True);e=dict(env)
  if mode=='best':e.update(BENDER_NATIVE_PC0_ENTRY='1',BENDER_NATIVE_REGION_PROOF='resident',BENDER_NATIVE_POLL_VISIBLE='1')
  else:e.update(BENDER_NATIVE_PC0_ENTRY='0',BENDER_NATIVE_REGION_PROOF='off',BENDER_NATIVE_POLL_VISIBLE='0')
  cmd=[B,'--aot',SRC/(name+'.ben'),'--native','--no-auto-pgo','-o',dst];p=run(cmd,e);(dst.parent/'build.log').write_bytes(p.stdout+p.stderr)
  if p.returncode:raise RuntimeError((name,mode,'build',p.returncode,p.stderr[-2000:]))
  native=Path(str(dst)+'-native')/'native.c'; code=native.read_text();a={'path':str(dst),'sha256':sha(dst),'native_c':str(native),'native_sha256':sha(native),'build_command':list(map(str,cmd)),'emission':{k:e[k] for k in ('BENDER_NATIVE_PC0_ENTRY','BENDER_NATIVE_REGION_PROOF','BENDER_NATIVE_POLL_VISIBLE')},'static_pc0':code.count('BenderNativeStep nx_') and code.count('_pc0(BenderFiber'),'static_region_hook':code.count('BENDER_NATIVE_MANDEL_HOOK();'),'static_poll_view':code.count('bender_native_poll_view(')}
  for tag,arg,stdin in [('small',small,SRC/'expected/input.1000.fa' if small is None else None),('perf',n,scratch/'input.fa' if n is None else None)]:
   p=run([dst]+([] if arg is None else [arg]),env,stdin);h=hashlib.sha256(p.stdout).hexdigest();a[tag]={'status':p.returncode,'sha256':h,'bytes':len(p.stdout)};assert p.returncode==0,(name,mode,tag,p.stderr[-1000:]);
   if tag=='small':assert h==w['gold_sha256'],(name,mode,'small',h,w['gold_sha256'])
  w['arms'][mode]=a
 assert w['arms']['control']['perf']['sha256']==w['arms']['best']['perf']['sha256'],(name,'perf mismatch')
 m['cases'][name]=w;(D/'manifest.json').write_text(json.dumps(m,indent=2)+'\n');print(name,'built, parity pass',[(k,v['static_pc0'],v['static_region_hook'],v['static_poll_view']) for k,v in w['arms'].items()],flush=True)
m['frozen']=True;(D/'manifest.json').write_text(json.dumps(m,indent=2)+'\n')

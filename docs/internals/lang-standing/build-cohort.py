#!/usr/bin/env python3
import hashlib,json,os,subprocess
from pathlib import Path
D=Path(__file__).resolve().parent;R=D/'artifacts'; B=R/'build/bender';src=R/'bench/benchmarksgame';out=R/'study-images';cases={'mandelbrot':1600,'nbody':5000000,'spectralnorm':2000,'fannkuch':10,'binary-trees':16};sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest();env={k:v for k,v in os.environ.items() if not k.startswith(('BENDER_','DYLD_','SBCL_'))};env.update(BENDER_NO_PROFILE='1',LC_ALL='C',BENDER_TOOLS=str(R/'tools'),BENDER_NATIVE_EXECUTORS='1',CC='/usr/bin/clang',XDG_CACHE_HOME=str(R/'study-cache'));m={'baseline_commit':'25f9732085c5f193f5301271b8662f2ed9b742e5','builder_sha256':sha(B),'runtime_sha256':sha(R/'build/libbender.a'),'compiler_version':subprocess.check_output(['/usr/bin/clang','--version']).decode(),'cases':{}}
for name,n in cases.items():
 row={'n':n,'source':str(src/(name+'.ben')),'source_sha256':sha(src/(name+'.ben')),'arms':{}}
 for mode in ('control','best'):
  dst=out/name/mode/'image';dst.parent.mkdir(parents=True,exist_ok=True);e=dict(env);e.update(BENDER_NATIVE_PC0_ENTRY='1' if mode=='best' else '0',BENDER_NATIVE_REGION_PROOF='resident' if mode=='best' else 'off',BENDER_NATIVE_POLL_VISIBLE='1' if mode=='best' else '0');cmd=[str(B),'--aot',row['source'],'--native','--no-auto-pgo','-o',str(dst)];p=subprocess.run(cmd,cwd=R,env=e,capture_output=True,timeout=240);(dst.parent/'build.log').write_bytes(p.stdout+p.stderr)
  if p.returncode:raise RuntimeError((name,mode,p.stderr[-1000:]))
  native=Path(str(dst)+'-native/native.c');txt=native.read_text();row['arms'][mode]={'argv':[str(dst),str(n)],'artifacts':{str(dst):sha(dst)},'native_sha256':sha(native),'source':str(native),'build_command':cmd,'settings':{k:e[k] for k in ('BENDER_NATIVE_PC0_ENTRY','BENDER_NATIVE_REGION_PROOF','BENDER_NATIVE_POLL_VISIBLE')},'static_pc0_sites':txt.count('_pc0(BenderFiber'),'static_region_sites':txt.count('BENDER_NATIVE_MANDEL_HOOK();'),'static_poll_view':txt.count('bender_native_poll_view(')}
 m['cases'][name]=row;(D/'build-manifest.json').write_text(json.dumps(m,indent=2)+'\n');print(name,'built',flush=True)

#!/usr/bin/env python3
import os,json,hashlib,subprocess
from pathlib import Path
D=Path(__file__).resolve().parent;R=D/'artifacts';base=json.load(open(D/'build-manifest.json'));prior=json.load(open(D.parent/'aot-final-rebench/manifest.json'));cross=json.load(open(D.parent/'mandel-crosslang/arms.json'));sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest();env={k:v for k,v in os.environ.items() if not k.startswith(('BENDER_','DYLD_','SBCL_'))};env.update(BENDER_NO_PROFILE='1',LC_ALL='C');runtimes={'python':['/opt/homebrew/bin/python3.14'],'ruby':['/opt/homebrew/opt/ruby/bin/ruby'],'ruby-yjit':['/opt/homebrew/opt/ruby/bin/ruby','--yjit'],'node':['/opt/homebrew/bin/node'],'bun':['/opt/homebrew/bin/bun'],'deno':['/opt/homebrew/bin/deno','run'],'lua':['/opt/homebrew/bin/lua'],'luajit':['/opt/homebrew/bin/luajit'],'chez':['/opt/homebrew/bin/chez','--script']};ext={'python':('python','py'),'ruby':('ruby','rb'),'ruby-yjit':('ruby','rb'),'node':('js','js'),'bun':('js','js'),'deno':('js','js'),'lua':('lua','lua'),'luajit':('lua','lua'),'chez':('chez','ss')};
for name,w in base['cases'].items():
 arms=w['arms'];n=w['n']
 for k,cmd in runtimes.items():
  folder,suffix=ext[k];p=R/f'bench/benchmarksgame/ports/{folder}/{name}.{suffix}';arms[k]={'argv':cmd+[str(p),str(n)],'artifacts':{cmd[0]:sha(cmd[0]),str(p):sha(p)}}
 if name in ('mandelbrot','nbody','spectralnorm'):
  exe='/opt/homebrew/bin/sbcl';p=R/f'study-sbcl/{name}.fasl';arms['sbcl-inline']={'argv':[exe,'--noinform','--no-userinit','--no-sysinit','--non-interactive','--load',str(p),'--eval',f'(cl-user::game-main {n})'],'artifacts':{exe:sha(exe),str(p):sha(p)}}
 if name=='mandelbrot':
  for a in cross['arms']:
   if a['name'] in ('C','Rust'):
    for p,h in a['artifacts'].items():assert sha(p)==h,p
    arms[a['name']]=a
 want=prior['cases'][name]['arms']['control']['perf']['sha256'];w['oracle']=want
 for k,a in arms.items():
  for p,h in a['artifacts'].items():assert sha(p)==h
  try:
   p=subprocess.run(a['argv'],capture_output=True,env=env,timeout=1800);got=hashlib.sha256(p.stdout).hexdigest();a['preflight']={'status':p.returncode,'digest':got,'stderr_tail':p.stderr.decode(errors='replace')[-1000:]};assert p.returncode==0 and got==want,(name,k,a['preflight']);print(name,k,'PASS',flush=True)
  except Exception as e:
   a['preflight_error']=str(e);(D/'manifest-incomplete.json').write_text(json.dumps(base,indent=2)+'\n');raise
 (D/'manifest-incomplete.json').write_text(json.dumps(base,indent=2)+'\n')
base['frozen']=True;(D/'manifest.json').write_text(json.dumps(base,indent=2)+'\n')

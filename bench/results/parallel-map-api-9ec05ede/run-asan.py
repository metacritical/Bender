#!/usr/bin/env python3
import os,pathlib,subprocess,json,time
out=pathlib.Path(__file__).resolve().parent;src=pathlib.Path('build/api-asan-source').resolve();src.mkdir(parents=True,exist_ok=False)
p=subprocess.Popen(['git','archive','370064a8'],stdout=subprocess.PIPE);subprocess.run(['tar','-x','-C',str(src)],stdin=p.stdout,check=True);p.stdout.close();assert p.wait()==0
base={k:v for k,v in os.environ.items() if not k.startswith(('BENDER','JANET'))}|{'BENDER_NO_PROFILE':'1','BENDER_GC_VERIFY':'1','ASAN_OPTIONS':'detect_leaks=0:abort_on_error=0','XDG_CACHE_HOME':str(src/'cache')}
flags='-O1 -g -fsanitize=address -fno-omit-frame-pointer -mllvm -asan-stack=0'
with (out/'asan-build.log').open('wb') as f:p=subprocess.run(['make','-j4','CFLAGS='+flags,'LDFLAGS=-rdynamic -fsanitize=address'],cwd=src,env=base,stdout=f,stderr=subprocess.STDOUT)
assert p.returncode==0
rows=[]
for arena in ['0','1']:
 for suite in ['proc-map','proc-map-liveness','proc-map-lifecycle','proc-map-resources','proc-map-saturated','proc','ev','lane-code-cache','p2-stop-pace']:
  name=f'asan-a{arena}-{suite}';start=time.monotonic();p=subprocess.run(['./build/bender',f'test/suite-{suite}.ben'],cwd=src,env=base|{'BENDER_GC_ARENA':arena},capture_output=True,timeout=180)
  (out/(name+'.stdout')).write_bytes(p.stdout);(out/(name+'.stderr')).write_bytes(p.stderr);rec={'name':name,'exit':p.returncode,'wall_s':time.monotonic()-start};rows.append(rec)
  with (out/'asan.jsonl').open('a') as f:f.write(json.dumps(rec)+'\n')
  print(name,p.returncode,flush=True)
(out/'asan-summary.json').write_text(json.dumps({'cases':len(rows),'passed':sum(r['exit']==0 for r in rows),'failures':[r for r in rows if r['exit']]},indent=2))
raise SystemExit(any(r['exit'] for r in rows))

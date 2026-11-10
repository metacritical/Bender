#!/usr/bin/env python3
import os,pathlib,subprocess,json,time,hashlib
out=pathlib.Path(__file__).resolve().parent
base={k:v for k,v in os.environ.items() if not k.startswith(('BENDER','JANET'))}
revision=subprocess.check_output(['git','rev-parse','HEAD'],text=True).strip()
(out/'provenance.json').write_text(json.dumps({'revision':revision,'binary_sha256':hashlib.sha256(pathlib.Path('build/bender').read_bytes()).hexdigest(),'archive_sha256':hashlib.sha256(pathlib.Path('build/libbender.a').read_bytes()).hexdigest(),'benchmark':'not rerun; previous performance belongs e9333845 binary; executable boot text identical after replacing only proc/map docstring','environment':'all inherited BENDER*/JANET* cleared; private supported AOT/cache; no NO_PROFILE full suite'},indent=2)+'\n')
for arena in ['0','1']:
 for lane in ['unset','0','2']:
  env=base|{'BENDER_GC_VERIFY':'1','BENDER_GC_ARENA':arena}
  if lane!='unset':env['BENDER_LANES']=lane
  for suite in ['proc-map','proc-map-lifecycle','proc-map-liveness','proc-map-resources','proc-map-saturated','proc-map-yield-contract']:
   name=f'target-a{arena}-l{lane}-{suite}';start=time.monotonic();p=subprocess.run(['./build/bender',f'test/suite-{suite}.ben'],env=env,capture_output=True,timeout=45)
   (out/(name+'.stdout')).write_bytes(p.stdout);(out/(name+'.stderr')).write_bytes(p.stderr)
   with (out/'targeted.jsonl').open('a') as f:f.write(json.dumps({'name':name,'exit':p.returncode,'wall_s':time.monotonic()-start})+'\n')
   print(name,p.returncode,flush=True)
   if p.returncode:raise SystemExit(p.returncode)
# Relevant ASan in immutable archive, separate build, no measured binary change.
src=pathlib.Path('build/review-asan-source').resolve();src.mkdir(parents=True,exist_ok=False)
a=subprocess.Popen(['git','archive',revision],stdout=subprocess.PIPE);subprocess.run(['tar','-x','-C',str(src)],stdin=a.stdout,check=True);a.stdout.close();assert a.wait()==0
asan=base|{'BENDER_NO_PROFILE':'1','BENDER_GC_VERIFY':'1','ASAN_OPTIONS':'detect_leaks=0:abort_on_error=0','XDG_CACHE_HOME':str(src/'cache')}
flags='-O1 -g -fsanitize=address -fno-omit-frame-pointer -mllvm -asan-stack=0'
with (out/'asan-build.log').open('wb') as f:p=subprocess.run(['make','-j4','CFLAGS='+flags,'LDFLAGS=-rdynamic -fsanitize=address'],cwd=src,env=asan,stdout=f,stderr=subprocess.STDOUT)
assert p.returncode==0
rows=[]
for arena in ['0','1']:
 for suite in ['proc-map','proc-map-lifecycle','proc-map-liveness','proc-map-resources','proc-map-saturated','proc-map-yield-contract','p2-stop-pace']:
  name=f'asan-a{arena}-{suite}';p=subprocess.run(['./build/bender',f'test/suite-{suite}.ben'],cwd=src,env=asan|{'BENDER_GC_ARENA':arena},capture_output=True,timeout=180)
  (out/(name+'.stdout')).write_bytes(p.stdout);(out/(name+'.stderr')).write_bytes(p.stderr);r={'name':name,'exit':p.returncode};rows.append(r)
  with (out/'asan.jsonl').open('a') as f:f.write(json.dumps(r)+'\n')
  print(name,p.returncode,flush=True)
(out/'asan-summary.json').write_text(json.dumps({'cases':len(rows),'passed':sum(r['exit']==0 for r in rows),'failures':[r for r in rows if r['exit']]},indent=2)+'\n')
# Known stop-pacing assertion is retained failed. Any feature-specific failure
# blocks full rollout; do not hide it or retry until green.
if any(r['exit'] and 'p2-stop-pace' not in r['name'] for r in rows):raise SystemExit('feature ASan failure')
env=base.copy()
for key,suffix in [('BENDER_AOT_TEST_ROOT','aot'),('XDG_CACHE_HOME','cache')]:
 p=pathlib.Path('build/review-full-'+suffix).resolve();p.mkdir(parents=True,exist_ok=True);env[key]=str(p)
for name,argv in [('full-make',['make','test']),('full-lanes',['python3','tools/check-lanes.py','--output',str(out/'check-lanes'),'--timeout','180'])]:
 start=time.monotonic()
 with (out/(name+'.log')).open('wb') as f:p=subprocess.run(argv,env=env,stdout=f,stderr=subprocess.STDOUT)
 (out/(name+'.json')).write_text(json.dumps({'argv':argv,'exit':p.returncode,'wall_s':time.monotonic()-start,'revision':revision,'binary_sha256':hashlib.sha256(pathlib.Path('build/bender').read_bytes()).hexdigest(),'extra_env':{k:v for k,v in env.items() if k.startswith(('BENDER','JANET','XDG_CACHE'))}},indent=2)+'\n');print(name,p.returncode,flush=True)
 if p.returncode:raise SystemExit(p.returncode)

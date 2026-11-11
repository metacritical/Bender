# AI-authored serial full-normal gate journal, profiling enabled.
# v1 invalid environment preserved separately. Not a replacement suite harness.
from pathlib import Path
import subprocess,os,json,sys,hashlib
ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'tmp/n1-gates-4bbc4cb6-v2'
ENV={k:v for k,v in os.environ.items() if not k.startswith(('BENDER_','JANET_')) and k not in ('CFLAGS','CPPFLAGS','CXXFLAGS','LDFLAGS','CPATH','C_INCLUDE_PATH','CPLUS_INCLUDE_PATH','LIBRARY_PATH','SDKROOT','MACOSX_DEPLOYMENT_TARGET','MAKEFLAGS','MFLAGS','NATIVE_EXECUTORS')}
ENV.update(BENDER_LANES='0',XDG_CACHE_HOME=str(OUT/'normal-cache'),BENDER_AOT_TEST_ROOT=str(OUT/'normal-aot'))
assert 'BENDER_NO_PROFILE' not in ENV and 'JANET_NO_PROFILE' not in ENV

def run(name,argv,cwd,env=ENV,timeout=180):
 records_path=OUT/'commands.json';records=json.loads(records_path.read_text()) if records_path.exists() else []
 record={'name':name,'argv':[str(x) for x in argv],'cwd':str(cwd),'env':{k:env[k] for k in env if k.startswith(('BENDER_','JANET_','ASAN_','UBSAN_','XDG_'))},'timeout':timeout,'profiling_disabled':bool(env.get('BENDER_NO_PROFILE') or env.get('JANET_NO_PROFILE'))}
 records.append(record);records_path.write_text(json.dumps(records,indent=2)+'\n')
 with (OUT/(name+'.log')).open('wb') as log:
  try:r=subprocess.run(record['argv'],cwd=cwd,env=env,stdout=log,stderr=log,timeout=timeout);record['exit']=r.returncode
  except subprocess.TimeoutExpired:record['exit']='timeout'
 records_path.write_text(json.dumps(records,indent=2)+'\n')
 print(name,record['exit'],flush=True)
 if record['exit']!=0:sys.exit(1)
 if any(s in (OUT/(name+'.log')).read_text(errors='replace') for s in ('ERROR: AddressSanitizer','runtime error:','UndefinedBehaviorSanitizer:')):sys.exit('fatal sanitizer diagnostic in '+name)

if __name__=='__main__':
 repo=OUT/'normal'
 run('normal-build',['make','-j1','all'],repo,timeout=600)
 products={str(p.relative_to(repo)):hashlib.sha256(p.read_bytes()).hexdigest() for p in (repo/'build/bender',repo/'build/libbender.a',repo/'build/libbender.dylib',repo/'build/c/bender.c')}
 (OUT/'normal-products.json').write_text(json.dumps(products,indent=2)+'\n')
 manifest=[('lane-stop',['sh','test/suite-lane-stop-straggler.sh'])]+[(p.name,['./build/bender',str(p.relative_to(repo))]) for p in sorted((repo/'test').glob('suite*.ben'))]+[('example-'+p.name,['./build/bender','-k',str(p.relative_to(repo))]) for p in sorted((repo/'examples').glob('*.ben'))]
 (OUT/'normal-full-case-manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
 assert len(manifest)==192
 for name,argv in manifest:run('normal-'+name,argv,repo)
 (OUT/'normal-full-complete.json').write_text(json.dumps({'cases':192,'passed':192,'profiling_disabled':False},indent=2)+'\n')

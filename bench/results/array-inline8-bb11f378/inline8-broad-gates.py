# AI-authored proportional committed-source gate driver; serial exact exits.
from pathlib import Path
import os,sys,json,subprocess,tempfile,hashlib,time,signal
ROOT=Path(__file__).resolve().parents[1];OUT=ROOT/'tmp/inline8-broad-bb11f378'
ENV={k:v for k,v in os.environ.items() if not k.startswith(('BENDER_','JANET_','GIT_')) and k not in ('CFLAGS','CPPFLAGS','LDFLAGS','CPATH','LIBRARY_PATH','MAKEFLAGS','MFLAGS','NATIVE_EXECUTORS')}
def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def save(p,x):p.write_text(json.dumps(x,indent=2,sort_keys=True)+'\n')
def roots():x=json.loads((OUT/'root.json').read_text());return Path(x['repo']),Path(x['parent'])
def envphase(parent,n):return dict(ENV,XDG_CACHE_HOME=str(parent/('cache-'+n)),BENDER_AOT_TEST_ROOT=str(parent/('aot-'+n)))
def verify(repo):
 for p,h in json.loads((OUT/'source-freeze.json').read_text()).items():assert sha(repo/p)==h,p

def run(name,argv,cwd,env,timeout=300):
 verify(cwd);jp=OUT/'commands.json';r=json.loads(jp.read_text()) if jp.exists() else [];x={'name':name,'argv':[str(a) for a in argv],'cwd':str(cwd),'env':{k:v for k,v in env.items() if k.startswith(('BENDER_','JANET_','XDG_','ASAN_','UBSAN_','N1_','SCRATCH_'))},'status':'started'};r.append(x);save(jp,r)
 with (OUT/(name+'.log')).open('wb') as log:
  p=subprocess.Popen(x['argv'],cwd=cwd,env=env,stdout=log,stderr=log,start_new_session=True)
  try:p.wait(timeout=timeout)
  except subprocess.TimeoutExpired:os.killpg(p.pid,signal.SIGKILL);p.wait();x['timed_out']=True
 x.update(exit=p.returncode,status='finished');save(jp,r);print(name,p.returncode,flush=True);assert not p.returncode and not x.get('timed_out')
 t=(OUT/(name+'.log')).read_text(errors='replace');assert not any(s in t for s in ('ERROR: AddressSanitizer','runtime error:','UndefinedBehaviorSanitizer:')),name;verify(cwd)
def setup():
 OUT.mkdir();head=subprocess.check_output(['git','rev-parse','HEAD'],cwd=ROOT,text=True).strip();assert head.startswith('bb11f378')
 parent=Path(tempfile.mkdtemp(prefix='inline8-broad-bb11f378-',dir=os.environ.get('TMPDIR','/tmp'))).resolve();repo=parent/'repo';repo.mkdir();p=subprocess.Popen(['git','archive',head],cwd=ROOT,stdout=subprocess.PIPE);subprocess.run(['tar','-x','-C',str(repo)],stdin=p.stdout,check=True);p.stdout.close();assert p.wait()==0
 freeze={row.split('  ',1)[1]:row.split('  ',1)[0] for row in (ROOT/'tmp/inline8-freeze-v2.sha256').read_text().splitlines()};save(OUT/'source-freeze.json',freeze)
 for phase in ('normal','native'):
  for kind in ('cache','aot'):(parent/(kind+'-'+phase)).mkdir()
 proof={}
 for name in ('test/fixtures/native-continuation.ben','test/fixtures/native-continuation-chain.ben'):
  target=repo/name;hits=sorted({str((a/name).resolve()) for a in target.parents if (a/name).exists()});assert hits==[str(target)];proof[name]=hits
 save(OUT/'root.json',{'repo':str(repo),'parent':str(parent),'source_commit':head,'profile_identity':proof});verify(repo)
def normal():
 repo,parent=roots();env=dict(envphase(parent,'normal'),BENDER_LANES='0');assert 'BENDER_NO_PROFILE' not in env
 run('normal-build',['make','-j1','all'],repo,env,600)
 cases=[('straggler',['sh','test/suite-lane-stop-straggler.sh'])]+[(p.name,['./build/bender',str(p.relative_to(repo))]) for p in sorted((repo/'test').glob('suite*.ben'))]+[('example-'+p.name,['./build/bender','-k',str(p.relative_to(repo))]) for p in sorted((repo/'examples').glob('*.ben'))];save(OUT/'normal-cases.json',cases);save(OUT/'discovery.json',{'ben':len(list((repo/'test').glob('suite*.ben'))),'examples':len(list((repo/'examples').glob('*.ben'))),'normal':len(cases),'lanes':3*(len(cases)+1)})
 for n,argv in cases:run('normal-'+n,argv,repo,env,180)
 save(OUT/'normal-complete.json',{'passed':len(cases),'compiled_feature':False,'label':'make-test-equivalent','profiling_enabled':True})
def lanes():
 repo,parent=roots();verify(repo);gd=subprocess.check_output(['git','rev-parse','--absolute-git-dir'],cwd=ROOT,text=True).strip();env=dict(ENV,GIT_DIR=gd,GIT_WORK_TREE=str(repo),GIT_OPTIONAL_LOCKS='0');head=subprocess.check_output(['git','rev-parse','HEAD'],cwd=repo,env=env,text=True).strip();assert head==json.loads((OUT/'root.json').read_text())['source_commit'];assert not subprocess.check_output(['git','diff',head,'--'],cwd=repo,env=env,text=True)
 save(OUT/'lane-launch.json',{'GIT_DIR':gd,'GIT_WORK_TREE':str(repo),'GIT_OPTIONAL_LOCKS':'0','HEAD':head,'tracked_diff':'','profiling_enabled':True,'checker_sha256':sha(repo/'tools/check-lanes.py')})
 target=OUT/'lane-stock';argv=[sys.executable,'tools/check-lanes.py','--output',str(target)];failure=None
 with (OUT/'lane-driver.log').open('wb') as log:
  p=subprocess.Popen(argv,cwd=repo,env=env,stdout=log,stderr=log)
  while p.poll() is None:
   journal=target/'trials.jsonl'
   if journal.exists():
    for line in journal.read_text().splitlines():
     try:x=json.loads(line)
     except json.JSONDecodeError:continue
     if not x['ok']:failure=x;break
    if failure:
     rows=subprocess.check_output(['ps','-axo','pid=,ppid='],text=True).splitlines();kids=[int(r.split()[0]) for r in rows if len(r.split())==2 and int(r.split()[1])==p.pid];p.terminate();p.wait(timeout=10)
     for pid in kids:
      try:os.killpg(pid,signal.SIGTERM)
      except ProcessLookupError:pass
     break
   time.sleep(.1)
  status=p.wait()
 save(OUT/'lane-result.json',{'exit':status,'first_failure':failure});assert not status and not failure
 s=json.loads((target/'summary.json').read_text());assert s['cases']==json.loads((OUT/'discovery.json').read_text())['lanes'] and s['passed']==s['cases'];print('stock lanes',s['passed'])
def enabled():
 repo,parent=roots();env=dict(envphase(parent,'native'),BENDER_LANES='0')
 # Existing build objects must refresh for new compile flags; force make
 # rebuild without deleting/reusing stale products, source hash stays frozen.
 run('feature-native-build',['make','-B','-j1','NATIVE_EXECUTORS=1','CFLAGS=-O2 -g -ffp-contract=off -DBENDER_EXPERIMENTAL_ARRAY_INLINE8','all'],repo,env,600)
 save(OUT/'feature-products.json',{p:sha(repo/p) for p in ('build/bender','build/libbender.a','build/bender.h','build/c/bender.c')})
 for birth in ('0','1'):
  e=dict(env,BENDER_ARRAY_INLINE8=birth)
  for suite in ('suite-array-inline8','suite-array','suite-gc-owner0-barrier','suite-process-heaps','suite-proc','suite-marsh','suite-debug','suite-quantum','suite-native-array-result'):
   run('feature-'+suite+'-b'+birth,['./build/bender','test/'+suite+'.ben'],repo,e,300)
  run('feature-scratch-b'+birth,['sh','test/suite-scratch-buffers.sh'],repo,dict(e,SCRATCH_TEST_OUT=str(parent/('scratch-b'+birth))),300)
 # N1 fixed runner is defaultcompiledout internally; explicitly instead pair
 # exact generated N1 C with feature/native runtime and matching defines.
 generated=parent/'length.c';run('feature-N1-emit',['./build/bender','test/native-length-emit.ben',generated],repo,env,180);expected=sha(generated)
 flags=['cc','-std=c99','-O1','-g','-ffp-contract=off','-DBENDER_EXPERIMENTAL_ARRAY_INLINE8','-DBENDER_NATIVE_EXECUTORS','-DBENDER_NATIVE_RETIRE_CENSUS=1','-Isrc/include','-Isrc/conf','-Isrc/core']
 for fixture in ('native-length','native-length-differential'):
  binary=parent/fixture;run('feature-'+fixture+'-build',flags+['-DNATIVE_LENGTH_C="'+str(generated)+'"','test/c/test-'+fixture+'.c','build/libbender.a','-lm','-lpthread','-ldl','-o',binary],repo,env,300)
  for birth in ('0','1'):assert sha(generated)==expected;run('feature-'+fixture+'-b'+birth,[binary],repo,dict(env,BENDER_ARRAY_INLINE8=birth,BENDER_NO_PROFILE='1'),180)
 save(OUT/'feature-complete.json',{'feature_native_build':True,'birth_controls':['0','1'],'semantic_suites_per_control':9,'scratch_per_control':1,'N1_executions':4,'focused_v2_combined_sanitizer_reuse':'same reviewed 11 source/test hashes, explicitly not rerun full Cartesian matrix'})
if __name__=='__main__':{'setup':setup,'normal':normal,'lanes':lanes,'enabled':enabled}[sys.argv[1]]()

# AI-authored proportional serial safety gate driver; exact exit journal.
from pathlib import Path
import subprocess,os,json,sys,hashlib,tempfile,time,signal
ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'tmp/array-gates-82551fbd'
ENV={k:v for k,v in os.environ.items() if not k.startswith(('BENDER_','JANET_')) and k not in ('CFLAGS','CPPFLAGS','CXXFLAGS','LDFLAGS','CPATH','C_INCLUDE_PATH','CPLUS_INCLUDE_PATH','LIBRARY_PATH','SDKROOT','MACOSX_DEPLOYMENT_TARGET','MAKEFLAGS','MFLAGS','NATIVE_EXECUTORS')}

def save(path,value):path.write_text(json.dumps(value,indent=2,sort_keys=True)+'\n')
def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def run(name,argv,cwd,env,timeout=180):
 journal=OUT/'commands.json';records=json.loads(journal.read_text()) if journal.exists() else []
 r={'name':name,'argv':[str(a) for a in argv],'cwd':str(cwd),'environment':{k:v for k,v in env.items() if k.startswith(('BENDER_','JANET_','XDG_','ASAN_','UBSAN_','N1_','SCRATCH_'))},'timeout_s':timeout,'status':'started'}
 records.append(r);save(journal,records)
 with (OUT/(name+'.log')).open('wb') as log:
  p=subprocess.Popen(r['argv'],cwd=cwd,env=env,stdout=log,stderr=log,start_new_session=True)
  try:p.wait(timeout=timeout);r['exit']=p.returncode
  except subprocess.TimeoutExpired:os.killpg(p.pid,signal.SIGKILL);p.wait();r['exit']=p.returncode;r['timed_out']=True
 r['status']='finished';save(journal,records);print(name,r['exit'],flush=True)
 if r['exit']!=0 or r.get('timed_out'):sys.exit(1)
 scan(OUT/(name+'.log'))
def scan(path):
 t=Path(path).read_text(errors='replace')
 if any(s in t for s in ('ERROR: AddressSanitizer','runtime error:','UndefinedBehaviorSanitizer:')):sys.exit('fatal sanitizer diagnostic: '+str(path))
def verify(repo):
 expected=json.loads((OUT/'source-freeze.json').read_text())
 for p,h in expected.items():assert sha(repo/p)==h,p

def setup():
 OUT.mkdir()
 commit=subprocess.check_output(['git','rev-parse','HEAD'],cwd=ROOT,text=True).strip();assert commit.startswith('82551fbd')
 parent=Path(tempfile.mkdtemp(prefix='array-gates-82551fbd-',dir=os.environ.get('TMPDIR','/tmp'))).resolve();repo=parent/'repo';repo.mkdir()
 p=subprocess.Popen(['git','archive',commit],cwd=ROOT,stdout=subprocess.PIPE);subprocess.run(['tar','-x','-C',str(repo)],stdin=p.stdout,check=True);p.stdout.close();assert p.wait()==0
 freeze={p:sha(ROOT/p) for p in ['src/core/array.c','test/suite-array.ben','test/c/test-array-ensure-validation.c','tools/loop-executor.ben']};save(OUT/'source-freeze.json',freeze)
 proof={}
 for path in ['test/fixtures/native-continuation.ben','test/fixtures/native-continuation-chain.ben']:
  target=repo/path;hits=sorted({str((a/path).resolve()) for a in target.parents if (a/path).exists()});assert hits==[str(target)];proof[path]=hits
 for n in ('cache-normal','aot-normal','cache-native','aot-native'):(parent/n).mkdir()
 save(OUT/'root.json',{'source_commit':commit,'parent':str(parent),'repo':str(repo),'profile_identity':proof})
 save(OUT/'compiler.json',{'argv':['cc'],'version':subprocess.check_output(['cc','--version'],text=True),'resolved':subprocess.check_output(['which','cc'],text=True).strip()})
 verify(repo)

def roots():
 x=json.loads((OUT/'root.json').read_text());return Path(x['repo']),Path(x['parent'])
def env_for(parent,phase):return dict(ENV,BENDER_LANES='0',XDG_CACHE_HOME=str(parent/('cache-'+phase)),BENDER_AOT_TEST_ROOT=str(parent/('aot-'+phase)))
def normal():
 repo,parent=roots();env=env_for(parent,'normal');assert 'BENDER_NO_PROFILE' not in env
 verify(repo);run('normal-build',['make','-j1','all'],repo,env,600)
 products={p:sha(repo/p) for p in ['build/bender','build/libbender.a','build/libbender.dylib','build/c/bender.c']};save(OUT/'normal-products.json',products)
 cases=[('lane-stop',['sh','test/suite-lane-stop-straggler.sh'])]+[(p.name,['./build/bender',str(p.relative_to(repo))]) for p in sorted((repo/'test').glob('suite*.ben'))]+[('example-'+p.name,['./build/bender','-k',str(p.relative_to(repo))]) for p in sorted((repo/'examples').glob('*.ben'))]
 save(OUT/'normal-cases.json',cases);save(OUT/'discovery.json',{'ben_suites':len(list((repo/'test').glob('suite*.ben'))),'examples':len(list((repo/'examples').glob('*.ben'))),'normal':len(cases),'lanes':3*(len(cases)+1)})
 for name,argv in cases:verify(repo);run('normal-'+name,argv,repo,env)
 save(OUT/'normal-complete.json',{'passed':len(cases),'label':'fail-fast make-test-equivalent','profiling_enabled':True,'lane_mode':'0'})
def lanes():
 repo,parent=roots();target=OUT/'lane-stock-v2';env=dict(ENV);assert 'BENDER_NO_PROFILE' not in env
 gd=subprocess.check_output(['git','rev-parse','--absolute-git-dir'],cwd=ROOT,text=True).strip()
 env.update(GIT_DIR=gd,GIT_WORK_TREE=str(repo),GIT_OPTIONAL_LOCKS='0')
 head=subprocess.check_output(['git','rev-parse','HEAD'],cwd=repo,env=env,text=True).strip()
 diff=subprocess.check_output(['git','diff',head,'--'],cwd=repo,env=env,text=True)
 top=subprocess.check_output(['git','rev-parse','--show-toplevel'],cwd=repo,env=env,text=True).strip()
 assert head==json.loads((OUT/'root.json').read_text())['source_commit'] and not diff and Path(top).resolve()==repo
 verify(repo)
 save(OUT/'lane-git-preflight-v2.json',{'GIT_DIR':gd,'GIT_WORK_TREE':str(repo),'GIT_OPTIONAL_LOCKS':'0','HEAD':head,'tracked_diff':diff,'resolved_top':top,'usage':'read-only checker provenance only'})
 argv=[sys.executable,'tools/check-lanes.py','--output',str(target)]
 save(OUT/'lane-launch-v2.json',{'argv':argv,'cwd':str(repo),'checker_sha256':sha(repo/'tools/check-lanes.py'),'modes':['default','0','2'],'profiling_enabled':True,'monitor':'external first failure; stock source unchanged'})
 with (OUT/'lane-driver-v2.log').open('wb') as log:
  p=subprocess.Popen(argv,cwd=repo,env=env,stdout=log,stderr=log);failure=None
  while p.poll() is None:
   journal=target/'trials.jsonl'
   if journal.exists():
    for line in journal.read_text().splitlines():
     try:r=json.loads(line)
     except json.JSONDecodeError:continue
     if not r['ok']:failure=r;break
    if failure:
     rows=subprocess.check_output(['ps','-axo','pid=,ppid='],text=True).splitlines();children=[int(row.split()[0]) for row in rows if len(row.split())==2 and int(row.split()[1])==p.pid]
     p.terminate();p.wait(timeout=10)
     for pid in children:
      try:os.killpg(pid,signal.SIGTERM)
      except ProcessLookupError:pass
     break
   time.sleep(.1)
  status=p.wait()
 save(OUT/'lane-result-v2.json',{'exit':status,'first_failure':failure})
 if status or failure:sys.exit(1)
 summary=json.loads((target/'summary.json').read_text());assert summary['cases']==json.loads((OUT/'discovery.json').read_text())['lanes'] and summary['passed']==summary['cases']
 verify(repo);print('stock lanes',summary['passed'],flush=True)
if __name__=='__main__':
 {'setup':setup,'normal':normal,'lanes':lanes}[sys.argv[1]]()

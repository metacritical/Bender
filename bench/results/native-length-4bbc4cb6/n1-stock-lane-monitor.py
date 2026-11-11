# AI-authored external first-failure monitor for unchanged stock check-lanes.
from pathlib import Path
import os,subprocess,time,json,signal,sys,hashlib
ROOT=Path(__file__).resolve().parents[1];OUT=ROOT/'tmp/n1-gates-4bbc4cb6-v2';repo=OUT/'normal';target=OUT/'lane-stock'
env={k:v for k,v in os.environ.items() if not k.startswith(('BENDER_','JANET_')) and k not in ('CFLAGS','CPPFLAGS','CXXFLAGS','LDFLAGS','CPATH','C_INCLUDE_PATH','CPLUS_INCLUDE_PATH','LIBRARY_PATH','SDKROOT','MACOSX_DEPLOYMENT_TARGET','MAKEFLAGS','MFLAGS','NATIVE_EXECUTORS')}
assert 'BENDER_NO_PROFILE' not in env and 'JANET_NO_PROFILE' not in env
argv=[sys.executable,'tools/check-lanes.py','--output',str(target)]
manifest={'argv':argv,'cwd':str(repo),'modes':['default','0','2'],'cases_per_mode':193,'total':579,'profiling_disabled':False,'checker_sha256':hashlib.sha256((repo/'tools/check-lanes.py').read_bytes()).hexdigest(),'environment_policy':'clear BENDER_*/JANET_*; stock checker creates private XDG/AOT roots and only each lane mode','timeout_s':180,'monitor':'poll journal; terminate checker then stop any already-started later child; never continue a failed gate'}
(OUT/'lane-launch.json').write_text(json.dumps(manifest,indent=2)+'\n')
with (OUT/'lane-stock-driver.log').open('wb') as log:
 child=subprocess.Popen(argv,cwd=repo,env=env,stdout=log,stderr=log)
 failure=None
 while child.poll() is None:
  journal=target/'trials.jsonl'
  if journal.exists():
   lines=journal.read_text().splitlines()
   for line in lines:
    try:record=json.loads(line)
    except json.JSONDecodeError:continue
    if not record['ok']:failure=record;break
   if failure:
    # Child cases run in independent process groups. Stock checker may start
    # the next case before this monitor sees its journal; stop it as well.
    processes=subprocess.check_output(['ps','-axo','pid=,ppid='],text=True)
    children=[int(row.split()[0]) for row in processes.splitlines() if len(row.split())==2 and int(row.split()[1])==child.pid]
    child.terminate();child.wait(timeout=10)
    for pid in children:
     try:os.killpg(pid,signal.SIGTERM)
     except ProcessLookupError:pass
    break
  time.sleep(.1)
 status=child.wait()
(OUT/'lane-monitor-result.json').write_text(json.dumps({'exit':status,'first_failure':failure},indent=2)+'\n')
if failure or status:sys.exit(1)
summary=json.loads((target/'summary.json').read_text());assert summary['cases']==579 and summary['passed']==579
print('stock check-lanes passed579 with external first-failure monitor')

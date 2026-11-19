"""AI-authored; uses the earlier pinned runtime and two matched compiled FASLs."""
import hashlib,itertools,json,os,re,subprocess,sys,time
from pathlib import Path
root=Path('/tmp/mandel-astra'); aot='/tmp/bender-clbg-hyr8MRI1/images/mandelbrot/default'; sbcl='/opt/homebrew/bin/sbcl'; arms=['aot','inline','notinline']; env=dict(os.environ,BENDER_NO_PROFILE='1',LC_ALL='C'); rows=[]
for n,orders in [(200,[arms]),(1600,[arms]+list(itertools.permutations(arms)))]:
 for block,order in enumerate(orders):
  for arm in order:
   cmd=[aot,str(n)] if arm=='aot' else [sbcl,'--noinform','--no-userinit','--no-sysinit','--non-interactive','--load',str(root/(arm+'.fasl')),'--eval',f'(game-main {n})']; start=time.perf_counter(); p=subprocess.run(['/usr/bin/time','-l']+cmd,env=env,capture_output=True,check=True); elapsed=time.perf_counter()-start; digest=hashlib.sha256(p.stdout).hexdigest(); assert digest==('b170aab43769d31e8148dfe09c5dd489488cc4740098bad5d9eb31a25558e9d1' if n==1600 else hashlib.sha256(Path('bench/benchmarksgame/expected/mandelbrot.200.out').read_bytes()).hexdigest()); raw=p.stderr.decode(); rows.append(dict(n=n,block=block,arm=arm,argv=cmd,output=digest,seconds=elapsed,instructions=int(re.search(r'(\d+)\s+instructions retired',raw)[1]),cycles=int(re.search(r'(\d+)\s+cycles elapsed',raw)[1]),raw=raw))
Path(__file__).with_name('runs.json').write_text(json.dumps(rows,indent=2)+'\n')

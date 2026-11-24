import subprocess,os,json,re,time,random,statistics,hashlib
from pathlib import Path
r=Path(__file__).parent; src=r/'src'; runner=src/'bench/ttfx-kernels/run_p1.py'
arms=['source','aot','native','sbcl']; exes=[src/'build/bender',r/'p1-aot',r/'p1-native',Path('/opt/homebrew/bin/sbcl')]; modes=['bender-source','bender-aot','bender-native','sbcl']; env=os.environ.copy(); env['BENDER_NO_PROFILE']='1'
for k in ('BENDER_PROFILE','BENDER_PROFILE_OUT','BENDER_AUTO_PGO'): env.pop(k,None)
rows=[]
for i in range(18):
 order=arms[i%4:]+arms[:i%4]
 if (i//4)%2: order.reverse()
 for pos,a in enumerate(order):
  j=arms.index(a); cmd=['python3',str(runner),'--mode',modes[j],'--binary',str(exes[j]),'--iterations','100000','--warmups','0','--samples','1']
  p=subprocess.run(cmd,cwd=src,env=env,text=True,capture_output=True,check=True); m=re.fullmatch(r'sample wall_s=([0-9.]+) kernel_s=([0-9.]+) validated=9\n',p.stdout)
  if not m: raise RuntimeError((cmd,p.stdout,p.stderr))
  rows.append(dict(round=i,phase='warmup' if i<2 else 'sample',position=pos,arm=a,wall=float(m[1]),kernel=float(m[2])))
(r/'results.json').write_text(json.dumps(rows,indent=2)+'\n')

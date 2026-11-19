#!/usr/bin/env python3
"""AI-authored serial process sample capture, output directed to regular file."""
import hashlib,json,os,subprocess,tempfile
from pathlib import Path
D=Path(__file__).resolve().parent;m=json.load(open(D.parent/'mandel-residency-audit/arms.json'));w=m['workloads'][0];arms={a['name']:a for a in w['arms'] if a['name'] in ('resident','sbcl-inline')};rows=[]
for block in range(12):
 for name in (['resident','sbcl-inline'] if block%2==0 else ['sbcl-inline','resident']):
  a=arms[name]
  for p,h in a['artifacts'].items(): assert hashlib.sha256(Path(p).read_bytes()).hexdigest()==h
  with tempfile.TemporaryFile() as stdout,tempfile.TemporaryFile() as stderr:
   p=subprocess.Popen(a['argv'],stdout=stdout,stderr=stderr,env=dict(os.environ,LC_ALL='C',BENDER_NO_PROFILE='1'));trace=D/(f'{name}-{block:02}.sample.txt');s=subprocess.run(['/usr/bin/sample',str(p.pid),'1','1','-mayDie','-file',str(trace)],capture_output=True,text=True);rc=p.wait();stdout.seek(0);payload=stdout.read();stderr.seek(0);err=stderr.read().decode(errors='replace')
  row={'block':block,'arm':name,'pid':p.pid,'sample_status':s.returncode,'sample_stdout':s.stdout,'sample_stderr':s.stderr,'trace':str(trace),'exit_status':rc,'digest':hashlib.sha256(payload).hexdigest(),'bytes':len(payload),'stderr':err};rows.append(row);(D/'collection.json').write_text(json.dumps(rows,indent=2)+'\n');assert rc==0 and row['digest']==w['stdout_sha256']

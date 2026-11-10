#!/usr/bin/env python3
import os,pathlib,subprocess,json,hashlib,re,time
out=pathlib.Path(__file__).resolve().parent
base={k:v for k,v in os.environ.items() if not k.startswith(('BENDER','JANET'))}|{'BENDER_NO_PROFILE':'1','BENDER_SPAWN_BATCH':'1','BENDER_CODE_CACHE':'1'}
provenance={'revision':subprocess.check_output(['git','rev-parse','HEAD'],text=True).strip(),'binary_sha256':hashlib.sha256(pathlib.Path('build/bender').read_bytes()).hexdigest(),'source_sha256':hashlib.sha256(pathlib.Path('bench/cross-runtime/proc-map-api.ben').read_bytes()).hexdigest(),'jobs':4096,'rounds':[0,100,10000],'lanes':[2,8],'reps':4,'mode':'default interpreted build; no runtime streaming imports','environment':{k:v for k,v in base.items() if k.startswith(('BENDER','JANET'))},'distribution':'extra publicAPI placement invocation outside work interval; not measured-job occupancy'}
(out/'benchmark-provenance.json').write_text(json.dumps(provenance,indent=2)+'\n')
names=['seq','actors','api16','api64'];orders=[[0,1,3,2],[1,2,0,3],[2,3,1,0],[3,0,2,1]]
for rep in range(4):
 for rounds in [0,100,10000]:
  for lanes in ([2,8] if rep%2==0 else [8,2]):
   for index in orders[rep]:
    mode=names[index];name=f'bench-r{rep}-w{rounds}-l{lanes}-{mode}'
    h=subprocess.run(['/bin/sh','-c','date; uptime; sysctl vm.swapusage; vm_stat'],capture_output=True);(out/(name+'.host-before')).write_bytes(h.stdout+h.stderr)
    argv=['/usr/bin/time','-l','./build/bender','bench/cross-runtime/proc-map-api.ben',mode,str(lanes),'4096',str(rounds)];start=time.monotonic()
    try:p=subprocess.run(argv,env=base,capture_output=True,timeout=90);code=p.returncode;stdout=p.stdout;stderr=p.stderr
    except subprocess.TimeoutExpired as e:code=124;stdout=e.stdout or b'';stderr=e.stderr or b''
    (out/(name+'.stdout')).write_bytes(stdout);(out/(name+'.stderr')).write_bytes(stderr)
    text=(stdout+stderr).decode(errors='replace');fields={k:float(v) for k,v in re.findall(r'([a-z0-9_]+_ms)=([0-9.]+)',text)};timing=re.search(r'([0-9.]+) real\s+([0-9.]+) user\s+([0-9.]+) sys',text);rss=re.search(r'(\d+)\s+maximum resident set size',text)
    ok=b'correct=true ' in stdout and b'proc-map-api-exit-ok' in stdout
    rec={'name':name,'rep':rep,'rounds':rounds,'lanes':lanes,'mode':mode,'argv':argv,'exit':code,'correct_markers':ok,'fields':fields,'wall_s':time.monotonic()-start,'real_user_sys_s':list(map(float,timing.groups())) if timing else None,'rss_bytes':int(rss[1]) if rss else None}
    with (out/'benchmark.jsonl').open('a') as f:f.write(json.dumps(rec)+'\n')
    h=subprocess.run(['/bin/sh','-c','uptime; sysctl vm.swapusage; vm_stat'],capture_output=True);(out/(name+'.host-after')).write_bytes(h.stdout+h.stderr)
    print(name,code,ok,fields,flush=True)
    if code or not ok:raise SystemExit('invalid benchmark '+name)

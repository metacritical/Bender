#!/usr/bin/env python3
"""AI-authored same-source comparison; no source/runtime changes or tuning."""
import subprocess,pathlib,os,json,time,re,hashlib
out=pathlib.Path(__file__).resolve().parent
base={k:v for k,v in os.environ.items() if not k.startswith(('BENDER','JANET'))}
base.update({'BENDER_LANES':'0','BENDER_NO_PROFILE':'1','XDG_CACHE_HOME':str(pathlib.Path('build/wave-run-cache').resolve()),'BENDER_AOT_TEST_ROOT':str(pathlib.Path('build/wave-aot').resolve())})
artifacts=['bench/cross-runtime/wave.ben','build/bender','build/libbender.a','build/wave-image','build/wave-image.c','build/wave-native','build/wave-native.c','build/wave-native-native/native.c','build/wave-native-native/native-names.txt','build/wave-native-native/native-executors.txt','build/.native-executors-mode']
(out/'provenance.json').write_text(json.dumps({'revision':subprocess.check_output(['git','rev-parse','HEAD'],text=True).strip(),'source':'unchanged master bench/cross-runtime/wave.ben','environment':{k:v for k,v in base.items() if k.startswith(('BENDER','JANET','XDG_CACHE'))},'hashes':{f:hashlib.sha256(pathlib.Path(f).read_bytes()).hexdigest() for f in artifacts},'matrix':'six paired repetitions each order alternates AB/BA: ABBA ABBA ABBA,12runs; no nativefallback timedarm because0kernels/0executors','profile':'NO_PROFILE runtime only; compiler ran without it; nativeprobe uses documented --no-auto-pgo, empty privatecache','units':'macOS time maximum resident set size BYTES; real/user/sys seconds; script phases integer ms'},indent=2)+'\n')
for pair in range(6):
 for arm in (['interpreter','image'] if pair%2==0 else ['image','interpreter']):
  name=f'pair{pair}-{arm}';cmd=['./build/bender','bench/cross-runtime/wave.ben','1000000'] if arm=='interpreter' else ['./build/wave-image','1000000'];argv=['/usr/bin/time','-l',*cmd]
  for suffix,when in [('host-before','before')]:
   h=subprocess.run(['/bin/sh','-c','date; uptime; sysctl vm.swapusage; vm_stat'],capture_output=True);(out/(name+'.'+suffix)).write_bytes(h.stdout+h.stderr)
  start=time.monotonic()
  try:p=subprocess.run(argv,env=base,capture_output=True,timeout=120);code=p.returncode;stdout=p.stdout;stderr=p.stderr
  except subprocess.TimeoutExpired as e:code=124;stdout=e.stdout or b'';stderr=e.stderr or b''
  wall=time.monotonic()-start;(out/(name+'.stdout')).write_bytes(stdout);(out/(name+'.stderr')).write_bytes(stderr)
  h=subprocess.run(['/bin/sh','-c','date; uptime; sysctl vm.swapusage; vm_stat'],capture_output=True);(out/(name+'.host-after')).write_bytes(h.stdout+h.stderr)
  text=stderr.decode(errors='replace');phase=re.search(r'^procs=1000000 result=1000000 spawn_ms=(\d+) wave_ms=(\d+) total_ms=(\d+)$',text,re.M);external=re.search(r'^\s*([\d.]+) real\s+([\d.]+) user\s+([\d.]+) sys\s*$',text,re.M);rss=re.search(r'^\s*(\d+)\s+maximum resident set size\s*$',text,re.M)
  ok=stdout.decode().strip()=='procs=1000000 result=1000000' and bool(phase and external and rss)
  rec={'pair':pair,'arm':arm,'argv':argv,'exit':code,'correct':ok,'wall_s':wall,'spawn_ms':int(phase[1]) if phase else None,'wave_ms':int(phase[2]) if phase else None,'total_ms':int(phase[3]) if phase else None,'real_s':float(external[1]) if external else None,'user_s':float(external[2]) if external else None,'sys_s':float(external[3]) if external else None,'rss_bytes':int(rss[1]) if rss else None}
  with (out/'trials.jsonl').open('a') as f:f.write(json.dumps(rec)+'\n')
  print(rec,flush=True)
  if code or not ok:raise SystemExit('invalid trial, stop')

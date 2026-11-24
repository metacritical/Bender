#!/usr/bin/env python3
# AI-authored cross-runtime rotated paired benchmark; each run validates its output.
import hashlib,json,math,os,random,statistics,subprocess,sys,time
from pathlib import Path
root=Path(sys.argv[1]); cases=sys.argv[2].split(','); pairs=7
sizes={'fasta':700000,'binary-trees':16,'k-nucleotide':None,'mandelbrot':1600,'spectralnorm':5500,'nbody':5000000,'fannkuch':10,'revcomp':None,'regex-redux':None}
env={k:v for k,v in os.environ.items() if not k.startswith(('BENDER_','DYLD_','SBCL_','BENCH_'))}; env.update(BENDER_NO_PROFILE='1',LC_ALL='C')
rng=random.Random(20261130); results={}
for case in cases:
 n=sizes[case]; src=root/'patched/checkout/bench/benchmarksgame'; reference=src/'expected/perf'/f'{case}.{n if n is not None else 400000}'; shafile=Path(str(reference)+'.sha256'); outfile=Path(str(reference)+'.out'); expected=shafile.read_text().split()[0].lower() if shafile.exists() else hashlib.sha256(outfile.read_bytes()).hexdigest(); stdin=src/'expected/input.400000.fa' if n is None else Path('/dev/null')
 arms=[('base-native',root/'base/images'/case/'native'),('patched-native',root/'patched/images'/case/'native'),('patched-plain',root/'patched/images'/case/'plain')]; times={a:[] for a,_ in arms}; rows=[]
 for i in range(-1,pairs):
  before=subprocess.check_output(['sysctl','-n','vm.loadavg'],text=True).strip(); order=arms[i%3:]+arms[:i%3]; entries=[]
  for name,image in order:
   e=dict(env); e['BENDER_NATIVE_EXECUTORS']='1' if 'native' in name else '0'; command=[str(image)]+([] if n is None else [str(n)]); start=time.perf_counter_ns()
   with stdin.open('rb') as fin: p=subprocess.run(command,stdin=fin,stdout=subprocess.PIPE,stderr=subprocess.PIPE,env=e,timeout=240)
   elapsed=time.perf_counter_ns()-start; digest=hashlib.sha256(p.stdout).hexdigest(); assert p.returncode==0 and digest==expected, (case,name,p.returncode,digest,expected,p.stderr[-1000:]); entries.append({'arm':name,'elapsed_ns':elapsed,'sha256':digest});
   if i>=0: times[name].append(elapsed)
  after=subprocess.check_output(['sysctl','-n','vm.loadavg'],text=True).strip(); rows.append({'pair':i,'load_before':before,'load_after':after,'order':entries})
 def ratio(den):
  logs=[math.log(a/b) for a,b in zip(times['patched-native'],times[den])]; boots=sorted(math.exp(statistics.mean(rng.choices(logs,k=pairs))) for _ in range(10000)); return {'geomean':math.exp(statistics.mean(logs)),'ci95':[boots[249],boots[9749]]}
 results[case]={'reference_sha256':expected,'median_seconds':{k:statistics.median(v)/1e9 for k,v in times.items()},'ratios':{'patched_native_over_baseline_native':ratio('base-native'),'patched_native_over_patched_plain':ratio('patched-plain')},'runs':rows}; (root/'results.json').write_text(json.dumps(results,indent=2)+'\n'); print(case,results[case]['median_seconds'],results[case]['ratios'],flush=True)

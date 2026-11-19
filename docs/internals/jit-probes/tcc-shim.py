#!/usr/bin/env python3
"""AI-authored requested probe-local TinyCC portability shim; no repo edits."""
import hashlib,json,pathlib,re,subprocess,time
R=pathlib.Path.cwd();O=R/'docs/internals/jit-probes';T=pathlib.Path('/tmp/jit-probe');rows=[]
def run(a):
 p=subprocess.run([str(x) for x in a],text=True,capture_output=True);r=dict(argv=[str(x) for x in a],status=p.returncode,stdout=p.stdout,stderr=p.stderr);rows.append(r);(O/'tcc-shim-commands.json').write_text(json.dumps(rows,indent=2)+'\n');return r
shim=T/'shim';shim.mkdir(exist_ok=True)
s=(R/'src/include/bender-native-poll.h').read_text().replace('__atomic_load_n(view->auto_suspend, __ATOMIC_RELAXED)','(*view->auto_suspend)')
(shim/'bender-native-poll.h').write_text(s)
(O/'poll-shim.diff').write_text('AI-authored PROBE COPY ONLY; AArch64 aligned-word relaxed read. Not a general C atomic replacement.\n- __atomic_load_n(view->auto_suspend, __ATOMIC_RELAXED)\n+ (*view->auto_suspend)\n')
src=R/'tmp/goose/third_party/tinycc';sdk=run(['xcrun','--show-sdk-path'])['stdout'].strip();tcc=T/'tcc/tcc'
run(['clang','-O2','-DBENDER_NATIVE_TELEMETRY=0','-Ibuild','-Isrc/include','-ffp-contract=off','-c',T/'executor.c','-o',T/'best-clang-O2.o'])
run([tcc,'-B'+str(src),'-DBENDER_NATIVE_TELEMETRY=0','-I'+str(shim),'-Ibuild','-Isrc/include','-I'+sdk+'/usr/include','-c',T/'executor.c','-o',T/'best-tcc.o'])
counts={}
for name in ['best-clang-O2','best-tcc']:
 text=run(['/opt/homebrew/opt/llvm/bin/llvm-objdump','-d',T/(name+'.o')])['stdout'];(O/(name+'-disassembly.txt')).write_text(text);cs={};current=None
 for line in text.splitlines():
  m=re.match(r'^[0-9a-f]+ <([^>]+)>:',line)
  if m: current=m[1];cs[current]=0
  elif current and re.match(r'^\s*[0-9a-f]+:\s+[0-9a-f]{8}\s',line):cs[current]+=1
 counts[name]=cs
(O/'tcc-shim-counts.json').write_text(json.dumps(counts,indent=2)+'\n')
assert run(['clang','-O2','-Ibuild','-Isrc/include','-Isrc/core','-I'+str(src),O/'tcc-parity.c',T/'best-clang-O2.o',T/'tcc/libtcc.o','build/libbender.a','-lm','-lpthread','-o',T/'tcc-parity'])['status']==0
for i in range(3): assert run([T/'tcc-parity',T/'executor.c',src,sdk+'/usr/include'])['status']==0
# Compare true interpreter output, no timing.
# PBM is binary; capture below without text decoding.
try:
 p=subprocess.run(['build/bender','bench/benchmarksgame/mandelbrot.ben','16'],capture_output=True);data={name:(T/(name+'.pbm')).read_bytes() for name in ['clang','tcc']};data['interpreter']=p.stdout
 (O/'parity.json').write_text(json.dumps({'n':16,'status':p.returncode,'bytes':{k:len(v) for k,v in data.items()},'sha256':{k:hashlib.sha256(v).hexdigest() for k,v in data.items()},'equal':len(set(data.values()))==1},indent=2)+'\n')
except FileNotFoundError:pass
print(json.dumps(counts,indent=2))

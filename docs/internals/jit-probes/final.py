#!/usr/bin/env python3
"""AI-authored final bounded code-shape, loading, and ORC control probes."""
import ctypes, json, pathlib, re, subprocess, time
R=pathlib.Path.cwd();O=R/'docs/internals/jit-probes';T=pathlib.Path('/tmp/jit-probe');rows=[]
def run(a,clock=False):
 t=time.perf_counter_ns();p=subprocess.run([str(x) for x in a],text=True,capture_output=True)
 r=dict(argv=[str(x) for x in a],status=p.returncode,stdout=p.stdout,stderr=p.stderr)
 if clock:r['ms']=(time.perf_counter_ns()-t)/1e6
 rows.append(r);(O/'final-commands.json').write_text(json.dumps(rows,indent=2)+'\n');return r
objdump='/opt/homebrew/opt/llvm/bin/llvm-objdump'; clang='/opt/homebrew/opt/llvm/bin/clang'
run(['clang','-O3','-ffp-contract=off','-Ibuild','-Isrc/include','-c',T/'control.c','-o',T/'control-clang.o'])
counts={}
for name in ['control-clang','control-tcc']:
 text=run([objdump,'-d',T/(name+'.o')])['stdout'];(O/(name+'-disassembly.txt')).write_text(text)
 current=None; cs={}
 for line in text.splitlines():
  m=re.match(r'^[0-9a-f]+ <([^>]+)>:',line)
  if m: current=m[1];cs[current]=0
  elif current and re.match(r'^\s*[0-9a-f]+:\s+[0-9a-f]{8}\s',line):cs[current]+=1
 counts[name]=cs
(O/'control-counts.json').write_text(json.dumps(counts,indent=2)+'\n')
# Record actual loaded sole-executor descriptor without executing VM code.
run(['python3','-c', 'import ctypes,time; t=time.perf_counter_ns(); h=ctypes.CDLL("/tmp/jit-probe/executor-linked.dylib"); h.jit_probe_descriptor.restype=ctypes.c_void_p; print("descriptor_nonzero=",bool(h.jit_probe_descriptor()),"load_and_get_ms=",(time.perf_counter_ns()-t)/1e6)'],True)
# ORC control uses the emitter's existing telemetry-off switch, not a TLS rewrite.
for i in range(3):
 run([clang,'-O3','-DBENDER_NATIVE_TELEMETRY=0','-ffp-contract=off','-Ibuild','-Isrc/include','-emit-llvm','-c',T/'executor.c','-o',T/'executor-no-telemetry.bc'],True)
 run([T/'orc',T/'executor-no-telemetry.bc',R/'build/libbender.dylib'],True)
print(json.dumps(counts,indent=2))

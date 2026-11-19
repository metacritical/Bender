#!/usr/bin/env python3
"""AI-authored libtcc and LLVM ORC follow-ups; bounded compilation only."""
import json,pathlib,subprocess,time,statistics,shlex
R=pathlib.Path.cwd();O=R/'docs/internals/jit-probes';T=pathlib.Path('/tmp/jit-probe');rows=[]
def run(a,clock=False):
 t=time.perf_counter_ns();p=subprocess.run([str(x) for x in a],text=True,capture_output=True)
 r=dict(argv=[str(x) for x in a],status=p.returncode,stdout=p.stdout,stderr=p.stderr)
 if clock:r['ms']=(time.perf_counter_ns()-t)/1e6
 rows.append(r);(O/'backend-commands.json').write_text(json.dumps(rows,indent=2)+'\n');return r
sdk=run(['xcrun','--show-sdk-path'])['stdout'].strip();src=R/'tmp/goose/third_party/tinycc';tcc=T/'tcc/tcc'
run([tcc,'-B'+str(src),'-c',T/'executor.i','-o',T/'executor-tcc.o'],True)
run(['clang','-O2','-I'+str(src),O/'tcc-memory.c',T/'tcc/libtcc.o','-o',T/'tcc-memory'])
for i in range(3): run([T/'tcc-memory',T/'executor.c',src,sdk+'/usr/include'])
# Test specific extension support separately, not a compatibility replacement.
for name,code in [('attribute','__attribute__((noinline)) int f(void){return 42;}'),('inline','static inline int g(void){return 42;} int f(void){return g();}'),('builtin','int f(int x){return __builtin_clz(x);}'),('tls','_Thread_local int x; int f(void){return ++x;}'),('gnu_tls','__thread int x; int f(void){return ++x;}'),('math','#include <math.h>\ndouble f(double x){return sqrt(x);}')]:
 p=T/(name+'.c');p.write_text(code+'\n');run([T/'tcc-memory',p,src,sdk+'/usr/include'])
# Control is also real emitted output, but has neither PC0 clone nor poll view.
p=pathlib.Path('/tmp/aot-final-vozyfvom/mandelbrot/control/image-native/native.c')
if p.exists():
 c=p.read_text();c=c[:c.index('static Bender cfun_executor_register')]+'\nconst BenderNativeCode *jit_probe_descriptor(void) { return &nx_1_code; }\n'
else: c=(O/'control.c').read_text()
(T/'control.c').write_text(c)
run([tcc,'-B'+str(src),'-Ibuild','-Isrc/include','-I'+sdk+'/usr/include','-c',T/'control.c','-o',T/'control-tcc.o'],True)
run([T/'tcc-memory',T/'control.c',src,sdk+'/usr/include'])
run(['otool','-tvV',T/'control-tcc.o'])
# Native runtime link test: do not run an executor, only resolve its descriptor.
run(['clang','-dynamiclib','-O3','-ffp-contract=off','-Ibuild','-Isrc/include',T/'executor.c','build/libbender.dylib','-o',T/'executor-linked.dylib'],True)
# ORC receives actual optimized bitcode, not a synthetic arithmetic function.
config='/opt/homebrew/opt/llvm/bin/llvm-config';clang='/opt/homebrew/opt/llvm/bin/clang';cpp='/opt/homebrew/opt/llvm/bin/clang++'
flags=shlex.split(run([config,'--cxxflags','--ldflags','--libs','orcjit','native','--system-libs'])['stdout'])
run([cpp,O/'orc.cpp',*flags,'-Wl,-rpath,/opt/homebrew/opt/llvm/lib','-o',T/'orc'])
for i in range(3):
 run([clang,'-O3','-ffp-contract=off','-Ibuild','-Isrc/include','-emit-llvm','-c',T/'executor.c','-o',T/'executor.bc'],True)
 run([T/'orc',T/'executor.bc',R/'build/libbender.dylib'],True)
# Library validation exception, not allow-jit, admits fresh ad-hoc dylibs.
(T/'loading.plist').write_text('<?xml version="1.0"?><!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd"><plist version="1.0"><dict><key>com.apple.security.cs.disable-library-validation</key><true/></dict></plist>')
run(['codesign','--force','--sign','-','--options','runtime','--entitlements',T/'loading.plist',T/'hardened'])
run([T/'hardened',T/'tiny-signed.dylib'])
print(json.dumps(rows,indent=2))

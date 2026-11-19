#!/usr/bin/env python3
"""AI-authored follow-up probes: SDK compatibility and macOS signing policy."""
import json, pathlib, subprocess, time
R=pathlib.Path.cwd(); O=R/'docs/internals/jit-probes'; T=pathlib.Path('/tmp/jit-probe'); rows=[]
def run(a, clock=False):
 s=time.perf_counter_ns(); p=subprocess.run([str(x) for x in a],text=True,capture_output=True)
 r={'argv':[str(x) for x in a],'status':p.returncode,'stdout':p.stdout,'stderr':p.stderr}
 if clock:r['ms']=(time.perf_counter_ns()-s)/1e6
 rows.append(r); (O/'extra-commands.json').write_text(json.dumps(rows,indent=2)+'\n'); return r
sdk=run(['xcrun','--show-sdk-path'])['stdout'].strip(); tcc=T/'tcc/tcc'; src=R/'tmp/goose/third_party/tinycc'
run([tcc,'-B'+str(src),'-Ibuild','-Isrc/include','-c',T/'executor.c','-o',T/'executor-tcc.o'],True)
run([tcc,'-B'+str(src),'-Ibuild','-Isrc/include','-I'+sdk+'/usr/include','-c',T/'executor.c','-o',T/'executor-tcc.o'],True)
run(['clang','-E','-P','-Ibuild','-Isrc/include',T/'executor.c','-o',T/'executor.i'])
run([tcc,'-c',T/'executor.i','-o',T/'executor-tcc.o'],True)
(T/'tiny.c').write_text('int probe_answer(void) { return 42; }\n')
run(['clang','-dynamiclib',T/'tiny.c','-o',T/'tiny.dylib'])
run(['codesign','-dvvv',T/'tiny.dylib']); run(['clang',O/'platform.c','-o',T/'platform'])
run([T/'platform',T/'tiny.dylib']); run([T/'platform'])
# Deliberately separate tests: loader with default ad-hoc, unsigned, and hardened hosts.
run(['codesign','--remove-signature',T/'tiny.dylib'])
run([T/'platform',T/'tiny.dylib'])
run(['clang','-dynamiclib',T/'tiny.c','-o',T/'tiny-signed.dylib'])
run(['clang',O/'platform.c','-o',T/'hardened'])
run(['codesign','--force','--sign','-','--options','runtime',T/'hardened'])
run([T/'hardened',T/'tiny-signed.dylib']); run([T/'hardened'])
(T/'allow-jit.plist').write_text('<?xml version="1.0"?><!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd"><plist version="1.0"><dict><key>com.apple.security.cs.allow-jit</key><true/></dict></plist>')
run(['codesign','--force','--sign','-','--options','runtime','--entitlements',T/'allow-jit.plist',T/'hardened'])
run([T/'hardened']); run([T/'hardened',T/'tiny-signed.dylib'])
print(json.dumps(rows,indent=2))

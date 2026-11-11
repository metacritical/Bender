# AI-authored transparent matching-runtime N1 configuration/GC gates.
# Compile/run equivalents of frozen tests, NOT the fixed-flags N1 runner.
from pathlib import Path
import importlib.util,hashlib,json,os,sys
ROOT=Path(__file__).resolve().parents[1];OUT=ROOT/'tmp/n1-gates-4bbc4cb6-v2';repo=OUT/'native'
spec=importlib.util.spec_from_file_location('gate',ROOT/'tmp/n1-gate-run-v2.py');g=importlib.util.module_from_spec(spec);spec.loader.exec_module(g)
ENV={k:v for k,v in g.ENV.items() if not k.startswith(('BENDER_','JANET_'))}
ENV.update(BENDER_LANES='0',XDG_CACHE_HOME=str(OUT/'configuration-cache'),BENDER_AOT_TEST_ROOT=str(OUT/'configuration-aot'),ASAN_OPTIONS='detect_leaks=0:abort_on_error=1',UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1')
for name in ('configuration-cache','configuration-aot'): (OUT/name).mkdir()
manifest=json.loads((OUT/'n1-native-focused/prepared.json').read_text());generated=OUT/'n1-native-focused/length.c'
source=repo/'build/c/bender.c';root=OUT/'configurations';root.mkdir()
tracked=['test/c/test-native-length.c','test/c/test-native-length-differential.c','test/native-length-emit.ben','test/native-length-differential.ben','tools/loop-executor.ben']
freeze={str(p):hashlib.sha256(p.read_bytes()).hexdigest() for p in [source,generated,ROOT/'tmp/n1-macrooff-counterpart.c']+[repo/p for p in tracked]}
assert freeze[str(generated)]==manifest['generated']['length.c']
(root/'inputs.json').write_text(json.dumps(freeze,indent=2)+'\n')
def verify():
 for path,expected in freeze.items():assert hashlib.sha256(Path(path).read_bytes()).hexdigest()==expected
base=['-std=c99','-Isrc/include','-Isrc/conf','-Isrc/core']
strict=['-O1','-g','-ffp-contract=off','-DBENDER_NATIVE_RETIRE_CENSUS=1']
configs=[('off',[]),('on',['-DBENDER_NATIVE_EXECUTORS']),('portable-off',['-DBENDER_NO_COMPUTED_GOTOS']),('portable-on',['-DBENDER_NATIVE_EXECUTORS','-DBENDER_NO_COMPUTED_GOTOS']),('asan-off',['-fsanitize=address,undefined','-fno-omit-frame-pointer','-mllvm','-asan-stack=0']),('asan-on',['-DBENDER_NATIVE_EXECUTORS','-fsanitize=address,undefined','-fno-omit-frame-pointer','-mllvm','-asan-stack=0'])]
suites=['suite-compile','suite-asm','suite-marsh','suite-debug','suite-fiber-capture','suite-interrupt','suite-gc-arena','suite-gc-stress','suite-gc-minor','suite-gc-slab-pages','suite-gc-owner0-barrier','suite-gc-queued-fiber-mark','suite-gc-lazy-attach','suite-gc-shallow-mark-order','suite-gc-env-queue','suite-gc-major-log','suite-gc-profile-scoped','suite-gc-verify-large-holder']
assert all((repo/('test/'+s+'.ben')).is_file() for s in suites)
for name,extra in configs:
 directory=root/name;directory.mkdir();flags=base+strict+extra
 env=dict(ENV)
 # Targeted N1 witnesses disable profiling. VM suites below deliberately don't.
 env['BENDER_NO_PROFILE']='1'
 verify();g.run(name+'-runtime-build',['cc']+flags+['-c',str(source),'-o',str(directory/'runtime.o')],repo,env=env,timeout=600)
 native='-DBENDER_NATIVE_EXECUTORS' in extra
 tests=[('direct',repo/'test/c/test-native-length.c'),('differential',repo/'test/c/test-native-length-differential.c')] if native else [('VM-counterpart',ROOT/'tmp/n1-macrooff-counterpart.c')]
 for label,test in tests:
  binary=directory/label
  verify();g.run(name+'-'+label+'-build',['cc']+flags+['-DNATIVE_LENGTH_C="'+str(generated)+'"',str(test),str(directory/'runtime.o'),'-lm','-lpthread','-ldl','-o',str(binary)],repo,env=env,timeout=600)
  expected=hashlib.sha256(binary.read_bytes()).hexdigest();(directory/(label+'-binary.json')).write_text(json.dumps({'sha256':expected,'argv':[str(binary)],'flags':flags},indent=2)+'\n')
  for arena in (['0','1'] if name.startswith('asan') else ['0']):
   verify();assert hashlib.sha256(binary.read_bytes()).hexdigest()==expected
   g.run(name+'-'+label+'-arena'+arena,[str(binary)],repo,env=dict(env,BENDER_GC_ARENA=arena),timeout=180)
 if name.startswith('portable') or name.startswith('asan'):
  cli=directory/'bender'
  g.run(name+'-cli-build',['cc']+flags+['src/mainclient/shell.c',str(directory/'runtime.o'),'-lm','-lpthread','-ldl','-o',str(cli)],repo,env=ENV,timeout=600)
  for arena in (['0','1'] if name.startswith('asan') else ['0']):
   for suite in (suites if name.startswith('asan') else ['suite-interrupt']):
    verify();g.run(name+'-'+suite+'-arena'+arena,[str(cli),'test/'+suite+'.ben'],repo,env=dict(ENV,BENDER_GC_ARENA=arena),timeout=180)
 verify()
 # Scan all nested logs as well, not just last process exit code.
 for log in OUT.glob(name+'-*.log'):
  text=log.read_text(errors='replace')
  assert not any(s in text for s in ('ERROR: AddressSanitizer','runtime error:','UndefinedBehaviorSanitizer:')),str(log)
(root/'complete.json').write_text(json.dumps({'configurations':[n for n,_ in configs],'fatal_gc_suites_per_arena':len(suites),'fatal_arenas':['0','1'],'same_frozen_emitted_C':True},indent=2)+'\n')

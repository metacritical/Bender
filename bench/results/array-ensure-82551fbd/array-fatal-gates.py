# AI-authored bounded combined sanitizer macrooff/on x arena0/1 runtime gates.
from pathlib import Path
import importlib.util,json
ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('g',ROOT/'tmp/array-gates.py');g=importlib.util.module_from_spec(spec);spec.loader.exec_module(g)
repo,parent=g.roots();root=parent/'fatal';root.mkdir();env=g.env_for(parent,'native')
env.update(ASAN_OPTIONS='detect_leaks=0:abort_on_error=1',UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1')
base=['-std=c99','-O1','-g','-ffp-contract=off','-fsanitize=address,undefined','-fno-omit-frame-pointer','-mllvm','-asan-stack=0','-Isrc/include','-Isrc/conf','-Isrc/core']
source=repo/'build/c/bender.c';frozen_source=g.sha(source);cfixture=repo/'test/c/test-array-ensure-validation.c'
suites=['suite-array','suite-marsh','suite-fiber-capture','suite-process-heaps','suite-gc-owner0-barrier','suite-gc-minor','suite-gc-arena','suite-gc-arena-trim','suite-gc-slab-pages','suite-gc-stress','suite-gc-queued-fiber-mark','suite-gc-lazy-attach','suite-debug','suite-compile','suite-asm','suite-interrupt']
assert all((repo/('test/'+s+'.ben')).exists() for s in suites)
# Frozen normal source C regression also runs separately before fatal modes.
normal=parent/'array-C-normal';normalflags=['-std=c99','-O1','-g','-ffp-contract=off','-Isrc/include','-Isrc/conf','-Isrc/core']
g.run('array-C-normal-build',['cc']+normalflags+['-DARRAY_ENSURE_AMALGAMATION="'+str(source)+'"',str(cfixture),'-lm','-lpthread','-ldl','-o',str(normal)],repo,env,600)
g.run('array-C-normal',[str(normal)],repo,dict(env,BENDER_NO_PROFILE='1'),180)
count=1;builds=1
for mode in ('off','on'):
 d=root/mode;d.mkdir();flags=base+(['-DBENDER_NATIVE_EXECUTORS'] if mode=='on' else []);runtime=d/'runtime.o';cli=d/'bender';fixture=d/'array-C';scratch=d/'scratch'
 g.verify(repo);assert g.sha(source)==frozen_source
 g.run('fatal-'+mode+'-runtime-build',['cc']+flags+['-c',str(source),'-o',str(runtime)],repo,env,600)
 g.run('fatal-'+mode+'-cli-build',['cc']+flags+['src/mainclient/shell.c',str(runtime),'-lm','-lpthread','-ldl','-o',str(cli)],repo,env,600)
 g.run('fatal-'+mode+'-array-C-build',['cc']+flags+['-DARRAY_ENSURE_AMALGAMATION="'+str(source)+'"',str(cfixture),'-lm','-lpthread','-ldl','-o',str(fixture)],repo,env,600)
 g.run('fatal-'+mode+'-scratch-build',['cc']+flags+['test/c/test-scratch-reentry.c',str(runtime),'-lm','-lpthread','-ldl','-o',str(scratch)],repo,env,600);builds+=4
 g.save(d/'artifacts.json',{'flags':flags,'source_sha256':frozen_source,'binaries':{str(p):g.sha(p) for p in (runtime,cli,fixture,scratch)}})
 for arena in ('0','1'):
  e=dict(env,BENDER_GC_ARENA=arena)
  g.run('fatal-'+mode+'-C-arena'+arena,[str(fixture)],repo,dict(e,BENDER_NO_PROFILE='1'),180);count+=1
  g.run('fatal-'+mode+'-scratch-arena'+arena,[str(scratch)],repo,dict(e,BENDER_SCRATCH_BUFFERS='1',BENDER_NO_PROFILE='1'),180);count+=1
  for suite in suites:
   # Profiling enabled VM semantics; no unsanitized AOT executable is counted
   # as sanitizer proof. Native-array/ABI AOT separately checked above.
   assert 'BENDER_NO_PROFILE' not in e
   g.run('fatal-'+mode+'-'+suite+'-arena'+arena,[str(cli),'test/'+suite+'.ben'],repo,e,180);count+=1
 g.verify(repo)
g.save(g.OUT/'fatal-complete.json',{'executable_invocations':count,'builds':builds,'macro_modes':['off','on'],'arena_modes':['0','1'],'VM_suites_per_combination':len(suites),'normal_C_included':True,'native_AOT_not_mislabeled_sanitized':True,'host_byte_overflow_gap':'positive int32 target fits host size_t64; watched saturation only, no giant allocation','pressure':'explicit defined size_t modulo, no global saturation policy'})

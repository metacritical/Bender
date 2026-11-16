#!/usr/bin/env python3
"""AI-authored focused experimental inline8 build/run, provenance and census.
Exact-source isolated generation, serial subprocesses, no timing claims.
"""
from pathlib import Path
import argparse,hashlib,importlib.util,json,os,re,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('c0',ROOT/'test/c0-fixture-source.py');c0=importlib.util.module_from_spec(spec);spec.loader.exec_module(c0)
INPUTS=['src/core/array.c','src/core/vm.c','src/core/gc.c','src/core/gc_mark.c','src/core/gc_sweep.c','src/core/gc_slab.c','src/core/gc_stack.c','src/core/gc_owner.c','src/core/gc_alloc.c','src/core/gc_trim.c','src/core/gc_sweep_heaps.c','src/core/gc_census.c','src/core/gc_barrier.c','src/core/gc_roots.c','src/core/gc_verify.c','src/core/gc_collect_scoped.c','src/core/gc_collect.c','src/core/gc_teardown.c','src/core/gc_scratch.c','src/core/gc_internal.h','src/core/util.h','src/core/state.h','src/include/bender.h','test/c/test-array-inline8.c','test/suite-array-inline8.ben','test/inline8-focused.py','test/inline8-measure.c']
ENV={k:v for k,v in os.environ.items() if not k.startswith(('BENDER_','JANET_')) and k not in ('CFLAGS','CPPFLAGS','LDFLAGS','CPATH','LIBRARY_PATH','MAKEFLAGS','MFLAGS')}
BASE=['cc','-std=c99','-O1','-g','-ffp-contract=off','-Isrc/include','-Isrc/conf','-Isrc/core']
NATIVE=[]
def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def save(p,x):p.write_text(json.dumps(x,indent=2,sort_keys=True)+'\n')
def inputs():return {p:sha(ROOT/p) for p in INPUTS}
def verify(out):
 m=json.loads((out/'inputs.json').read_text());assert m==inputs(),'frozen source/test changed'
 c0.verify(ROOT,out/'source')
def run(out,name,argv,env,timeout=300):
 verify(out);jp=out/'commands.json';records=json.loads(jp.read_text()) if jp.exists() else [];r={'name':name,'argv':[str(x) for x in argv],'env':{k:v for k,v in env.items() if k.startswith(('BENDER_','JANET_','XDG_','ASAN_','UBSAN_'))},'cwd':str(ROOT),'status':'started'};records.append(r);save(jp,records)
 with (out/(name+'.out')).open('wb') as stdout,(out/(name+'.err')).open('wb') as stderr:
  p=subprocess.run(r['argv'],cwd=ROOT,env=env,stdout=stdout,stderr=stderr,timeout=timeout)
 r.update(exit=p.returncode,status='finished');save(jp,records);print(name,p.returncode,flush=True)
 assert p.returncode==0,(name,p.returncode)
 for suffix in ('.out','.err'):
  t=(out/(name+suffix)).read_text(errors='replace');assert not any(s in t for s in ('ERROR: AddressSanitizer','runtime error:','UndefinedBehaviorSanitizer:')),name
 verify(out)
def prepare(out):
 out.mkdir();save(out/'inputs.json',inputs());c0.generate(out/'source','cc',['-O1','-g','-ffp-contract=off']);(out/'cache').mkdir();(out/'aot').mkdir();verify(out)
def focused(out):
 env=dict(ENV,BENDER_NO_PROFILE='1',BENDER_LANES='0',XDG_CACHE_HOME=str(out/'cache'),BENDER_AOT_TEST_ROOT=str(out/'aot'))
 source=out/'source/bender.c'
 configs=[('off',[]),('on',['-DBENDER_EXPERIMENTAL_ARRAY_INLINE8']),('asan-on',['-DBENDER_EXPERIMENTAL_ARRAY_INLINE8','-fsanitize=address,undefined','-fno-omit-frame-pointer','-mllvm','-asan-stack=0'])]
 for name,extra in configs:
  binary=out/(name+'-C');run(out,name+'-C-build',BASE+extra+['-DINLINE8_AMALGAMATION="'+str(source)+'"','test/c/test-array-inline8.c','-lm','-lpthread','-ldl','-o',binary],env)
  for births in (['0','1'] if name!='off' else ['1']):
   for arena in (['0','1'] if name=='asan-on' else ['1']):run(out,name+'-C-b'+births+'-a'+arena,[binary],dict(env,BENDER_ARRAY_INLINE8=births,BENDER_GC_ARENA=arena,ASAN_OPTIONS='detect_leaks=0:abort_on_error=1',UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1'))
  runtime=out/(name+'-runtime.o');cli=out/(name+'-bender');run(out,name+'-runtime-build',BASE+extra+['-c',source,'-o',runtime],env)
  run(out,name+'-cli-build',BASE+extra+['src/mainclient/shell.c',runtime,'-lm','-lpthread','-ldl','-o',cli],env)
  for births in (['0','1'] if name!='off' else ['1']):
   for suite in ['suite-array-inline8','suite-array','suite-gc-owner0-barrier','suite-process-heaps','suite-marsh','suite-debug','suite-proc','suite-quantum']:
    run(out,name+'-'+suite+'-b'+births,[cli,'test/'+suite+'.ben'],dict(env,BENDER_ARRAY_INLINE8=births,ASAN_OPTIONS='detect_leaks=0:abort_on_error=1',UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1'))
  if name=='on':
   # Bounded native indexed-array semantic counterpart; not emitter redesign
   # or the full native matrix. Current runtime macro matches its CLI.
   native=out/'native-runtime.o';nativecli=out/'native-bender'
   run(out,'native-runtime-build',BASE+extra+['-DBENDER_NATIVE_EXECUTORS','-c',source,'-o',native],env)
   run(out,'native-cli-build',BASE+extra+['-DBENDER_NATIVE_EXECUTORS','src/mainclient/shell.c',native,'-lm','-lpthread','-ldl','-o',nativecli],env)
   for births in ('0','1'):
    run(out,'native-array-parity-b'+births,[nativecli,'test/suite-native-array-result.ben'],dict(env,BENDER_ARRAY_INLINE8=births,BENDER_NATIVE_EXECUTORS='1'))
  # Explicit lane value/cycle copy; destination flag normalization not observed.
  run(out,name+'-worker-lanes',[cli,'test/suite-array-inline8.ben'],dict(env,BENDER_ARRAY_INLINE8='1',BENDER_LANES='2',ASAN_OPTIONS='detect_leaks=0:abort_on_error=1',UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1'))
 save(out/'focused-complete.json',{'configs':[n for n,_ in configs],'source_frozen':True})
def instrument(source):
 # Small expression-local scopes around ONLY actual array payload requests.
 for call in ['array_allocate(sizeof(Bender), capacity)','array_allocate(sizeof(Bender), (size_t) n)','bender_realloc(old, (size_t) capacity * sizeof(Bender))','bender_malloc((size_t) capacity * sizeof(Bender))','bender_realloc(array->data, array->count * sizeof(Bender))']:
  assert source.count(call)==1,(call,source.count(call))
 # Use scoped wrapper calls; wrapper resets scope after exact allocator call.
 wrappers='''static void *scope_array_allocate(size_t size,int32_t n){request_scope=1;void *p=array_allocate(size,n);request_scope=0;return p;}\nstatic void *scope_payload_realloc(void *old,size_t n){request_scope=1;void *p=bender_realloc(old,n);request_scope=0;return p;}\nstatic void *scope_payload_malloc(size_t n){request_scope=1;void *p=bender_malloc(n);request_scope=0;return p;}\nstatic void scope_payload_free(void *old){request_scope=1;bender_free(old);request_scope=0;}\n'''
 needle='static void bender_array_impl(BenderArray *array, int32_t capacity) {';assert source.count(needle)==1;source=source.replace(needle,wrappers+'\n'+needle)
 source=source.replace('array_allocate(sizeof(Bender), capacity)','scope_array_allocate(sizeof(Bender), capacity)',1).replace('array_allocate(sizeof(Bender), (size_t) n)','scope_array_allocate(sizeof(Bender), (size_t) n)',1).replace('newData = bender_realloc(old, (size_t) capacity * sizeof(Bender));','newData = scope_payload_realloc(old, (size_t) capacity * sizeof(Bender));',1).replace('newData = bender_malloc((size_t) capacity * sizeof(Bender));','newData = scope_payload_malloc((size_t) capacity * sizeof(Bender));\n        spills++;',1).replace('newData = bender_realloc(array->data, array->count * sizeof(Bender));','newData = scope_payload_realloc(array->data, array->count * sizeof(Bender));',1)
 source=source.replace('bender_free(array->data);','scope_payload_free(array->data);').replace('bender_free(((BenderArray *) mem)->data);','scope_payload_free(((BenderArray *) mem)->data);')
 # GC definition occurs after arrays; declaration inserted before its use.
 needle='void *bender_gcalloc(enum BenderMemoryType type, size_t size) {';assert source.count(needle)==1;source=source.replace(needle,needle+'\n    if(type==BENDER_MEMORY_ARRAY || type==BENDER_MEMORY_ARRAY_WEAK){array_births++;array_gc_bytes+=size;}')
 needle='        fiber->stacktop = fiber->stackstart;\n        vm_checkgc_pcnext();\n    }\n\n    VM_OP(JOP_MAKE_TUPLE)';assert source.count(needle)==1
 source=source.replace(needle,'        completed_array(count, !!(bender_unwrap_array(stack[D])->gc.flags & 0x10000u));\n'+needle)
 needle='static void bender_deinit_impl(int for_exit) {';assert source.count(needle)==1;source=source.replace(needle,needle+'\n    sample_state();')
 return source

def measure(out):
 verify(out);text=instrument((out/'source/bender.c').read_text());generated=out/'measure.c';generated.write_text(text);save(out/'measure-generated.json',{'sha256':sha(generated),'inputs':inputs(),'native_macro':False})
 env=dict(ENV,BENDER_NO_PROFILE='1',BENDER_LANES='0',XDG_CACHE_HOME=str(out/'cache'),BENDER_AOT_TEST_ROOT=str(out/'aot'))
 for mode,extra in [('compiled-off',[]),('compiled-on',['-DBENDER_EXPERIMENTAL_ARRAY_INLINE8'])]:
  binary=out/('measure-'+mode);run(out,mode+'-measure-build',['cc','-std=c99','-O2','-g','-ffp-contract=off','-DBENDER_ALLOC_COUNT','-Isrc/include','-Isrc/conf','-Isrc/core']+extra+['-DINLINE8_MEASURE_AMALGAMATION="'+str(generated)+'"','test/inline8-measure.c','-lm','-lpthread','-ldl','-o',binary],env)
 source='/Users/pankajdoharey/Development/Projects/ML/ttfx/janet-port/bin/ttfx-cli.ben'
 workloads={'library':['test/suite-array.ben'],'decrypt':[source,'--seed','42','--text','HELLO','--dump-frames','--max-frames','400','decrypt'],'scattered':[source,'--seed','42','--text','HELLO','--dump-frames','--max-frames','400','scattered']}
 deps={str(p):sha(p) for p in Path(source).parent.parent.rglob('*.ben')};save(out/'workload-dependencies.json',deps)
 results={}
 for work,args in workloads.items():
  for mode,binary,birth in [('compiled-off','measure-compiled-off','1'),('births-off','measure-compiled-on','0'),('births-on','measure-compiled-on','1')]:
   name=work+'-'+mode;assert deps=={str(p):sha(p) for p in Path(source).parent.parent.rglob('*.ben')};run(out,name,[out/binary]+args,dict(env,BENDER_ARRAY_INLINE8=birth),600)
   err=(out/(name+'.err')).read_text();row=re.search(r'INLINE8_RESULT (.*)',err);assert row;results[name]={k:int(v) for k,v in re.findall(r'(\w+)=(\d+)',row[1])};results[name]['stdout_sha256']=sha(out/(name+'.out'))
   if work!='library':assert re.search(r'^frames='+('400' if work=='decrypt' else '33')+r'$',err,re.M)
  outputs=[(out/(work+'-'+m+'.out')).read_bytes() for m in ('compiled-off','births-off','births-on')]
  if work=='library':
   # Existing suite reports elapsed time, not deterministic program output.
   outputs=[re.sub(rb'in [0-9.]+ seconds',b'in <elapsed> seconds',x) for x in outputs]
  assert outputs[0]==outputs[1]==outputs[2],work
 save(out/'measurement-results.json',results)
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('action',choices=['prepare','focused','measure']);p.add_argument('out',type=Path);a=p.parse_args();out=a.out.resolve();{'prepare':prepare,'focused':focused,'measure':measure}[a.action](out)

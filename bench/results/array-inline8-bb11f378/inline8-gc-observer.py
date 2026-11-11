# AI-authored separately frozen native-OFF entry-count correction, not census.
from pathlib import Path
import importlib.util,json,re,hashlib,os,sys
ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('f',ROOT/'test/inline8-focused.py');f=importlib.util.module_from_spec(spec);spec.loader.exec_module(f)
semantic=ROOT/'tmp/inline8-frozen-v2';out=ROOT/'tmp/inline8-gc-correction-v2'
def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def verify():
 f.verify(semantic);m=json.loads((out/'freeze.json').read_text())
 for p,h in m['inputs'].items():assert sha(p)==h,p

def prepare():
 f.verify(semantic);out.mkdir();text=(semantic/'source/bender.c').read_text()
 hooks={'static void bender_collect_body(void) {':'gc_major_entry','static void bender_collect_minor_body(void) {':'gc_minor_entry','void bender_collect_fiber_minor(BenderFiber *f) {':'gc_fiber_entry','void bender_collect_process(BenderProcess *proc) {':'gc_process_entry'}
 for needle,counter in hooks.items():assert text.count(needle)==1; text=text.replace(needle,needle+'\n    '+counter+'++;',1)
 (out/'observed.c').write_text(text)
 f.save(out/'freeze.json',{'inputs':{str(p):sha(p) for p in [Path(__file__),ROOT/'tmp/inline8-gc-observer.c',out/'observed.c',semantic/'source/bender.c']},'semantic_source_hashes':f.inputs(),'hooks':hooks,'meaning':'major/minor body entry even if suspend returns; scoped APIs may fall back/nest global minor; do NOT sum as unique collections; no allocation/callback/threshold/flow changes','native_macro':False,'RSS':'getrusage RUSAGE_SELF ru_maxrss true OS process highwater; macOS bytes, instrumented inconclusive'})
def run(name,argv,env):
 verify();jp=out/'commands.json';records=json.loads(jp.read_text()) if jp.exists() else [];r={'name':name,'argv':[str(a) for a in argv],'cwd':str(ROOT),'env':{k:v for k,v in env.items() if k.startswith(('BENDER_','JANET_','XDG_'))},'status':'started'};records.append(r);f.save(jp,records)
 import subprocess
 with (out/(name+'.out')).open('wb') as a,(out/(name+'.err')).open('wb') as b:p=subprocess.run(r['argv'],cwd=ROOT,env=env,stdout=a,stderr=b,timeout=600)
 r.update(status='finished',exit=p.returncode);f.save(jp,records);print(name,p.returncode,flush=True);assert not p.returncode;verify()
def build():
 env=dict(f.ENV,BENDER_NO_PROFILE='1',BENDER_LANES='0',XDG_CACHE_HOME=str(semantic/'cache'))
 run('build',['cc','-std=c99','-O2','-g','-ffp-contract=off','-DBENDER_EXPERIMENTAL_ARRAY_INLINE8','-Isrc/include','-Isrc/conf','-Isrc/core','-DINLINE8_GC_AMALGAMATION="'+str(out/'observed.c')+'"','tmp/inline8-gc-observer.c','-lm','-lpthread','-ldl','-o',out/'observer'],env)
 run('observer-semantic-smoke',[out/'observer','-e','(gccollect) (assert (= 8 (length @[0 1 2 3 4 5 6 7]))) (print :observer-ok)'],dict(env,BENDER_ARRAY_INLINE8='1'))
 text=(out/'observer-semantic-smoke.err').read_text();match=re.search(r'major_body=(\d+)',text);assert match and int(match[1])>0
 f.save(out/'semantic-smoke.json',{'exit':0,'major_entry_positive':True,'observer_binary_sha256':sha(out/'observer')})
def measure():
 env=dict(f.ENV,BENDER_NO_PROFILE='1',BENDER_LANES='0',XDG_CACHE_HOME=str(semantic/'cache'))
 source=Path('/Users/pankajdoharey/Development/Projects/ML/ttfx/janet-port/bin/ttfx-cli.ben');deps={str(p):sha(p) for p in source.parent.parent.rglob('*.ben')};f.save(out/'dependencies.json',deps)
 results={}
 for work in ('decrypt','scattered'):
  for birth in ('0','1'):
   assert deps=={str(p):sha(p) for p in source.parent.parent.rglob('*.ben')}
   name=work+'-birth'+birth;argv=[out/'observer',source,'--seed','42','--text','HELLO','--dump-frames','--max-frames','400',work];run(name,argv,dict(env,BENDER_ARRAY_INLINE8=birth))
   text=(out/(name+'.err')).read_text();assert re.search(r'^frames='+('400' if work=='decrypt' else '33')+'$',text,re.M);row=re.search(r'INLINE8_GC_ENTRIES (.*)',text);assert row;results[name]={k:int(v) for k,v in re.findall(r'(\w+)=(\d+)',row[1])};results[name]['output_sha256']=sha(out/(name+'.out'))
  assert results[work+'-birth0']['output_sha256']==results[work+'-birth1']['output_sha256']
 f.save(out/'results.json',results)
if __name__=='__main__':{'prepare':prepare,'build':build,'measure':measure}[sys.argv[1]]()

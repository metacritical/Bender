# AI-authored two balanced uninstrumented ordinary-VM memory pairs, no timing.
from pathlib import Path
import importlib.util,subprocess,os,json,hashlib,sys
ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('g',ROOT/'tmp/inline8-broad-gates.py');g=importlib.util.module_from_spec(spec);spec.loader.exec_module(g)
repo,parent=g.roots();out=g.OUT/'uninstrumented-memory';out.mkdir()
g.verify(repo)
# Source exactly committed uninstrumented amalgamation, feature ON/native OFF.
# Link fresh runtime + original CLI; no allocator/collector/reporting hooks.
source=repo/'build/c/bender.c';flags=['cc','-std=c99','-O2','-g','-ffp-contract=off','-DBENDER_EXPERIMENTAL_ARRAY_INLINE8','-Isrc/include','-Isrc/conf']
env=dict(g.ENV,BENDER_NO_PROFILE='1',BENDER_LANES='0',XDG_CACHE_HOME=str(parent/'cache-normal'))
runtime=parent/'memory-runtime.o';binary=parent/'memory-bender'
g.run('memory-uninstrumented-runtime-build',flags+['-c',source,'-o',runtime],repo,env,600)
g.run('memory-uninstrumented-cli-build',flags+['src/mainclient/shell.c',runtime,'-lm','-lpthread','-ldl','-o',binary],repo,env,600)
expected=g.sha(binary);src=Path('/Users/pankajdoharey/Development/Projects/ML/ttfx/janet-port/bin/ttfx-cli.ben');deps={str(p):g.sha(p) for p in src.parent.parent.rglob('*.ben')}
g.save(out/'freeze.json',{'binary_sha256':expected,'runtime_sha256':g.sha(runtime),'amalgamation_sha256':g.sha(source),'source_commit':'bb11f378637f9828765f0963e4848b5cd1a36794','flags':flags,'native_macro':False,'workload_dependencies':deps,'method':'os.wait4 per direct child, ru_maxrss macOS bytes; NO timing inference; four serial runs off/on then on/off; uninstrumented original CLI/runtime, no GC/slab hooks'})
results=[]
for i,birth in enumerate(('0','1','1','0')):
 g.verify(repo);assert g.sha(binary)==expected and deps=={str(p):g.sha(p) for p in src.parent.parent.rglob('*.ben')}
 argv=[str(binary),str(src),'--seed','42','--text','HELLO','--dump-frames','--max-frames','400','decrypt'];e=dict(env,BENDER_ARRAY_INLINE8=birth)
 record={'index':i,'births':birth,'argv':argv,'env':{k:v for k,v in e.items() if k.startswith(('BENDER_','XDG_'))},'status':'started'};results.append(record);g.save(out/'results.json',results)
 with (out/(str(i)+'.out')).open('wb') as a,(out/(str(i)+'.err')).open('wb') as b:
  child=subprocess.Popen(argv,cwd=repo,env=e,stdout=a,stderr=b)
  pid,status,usage=os.wait4(child.pid,0);child.returncode=os.waitstatus_to_exitcode(status)
 record.update(status='finished',exit=child.returncode,ru_maxrss_bytes=usage.ru_maxrss,stdout_sha256=g.sha(out/(str(i)+'.out')));g.save(out/'results.json',results);assert child.returncode==0
 assert 'frames=400' in (out/(str(i)+'.err')).read_text();assert record['stdout_sha256']=='c0110a1a41194d5f32f7cf9b4606a2b3d110ef10808da48b879ac729fac727da'
 print(i,'births',birth,'exit',child.returncode,'RSSbytes',usage.ru_maxrss,flush=True)
g.save(out/'summary.json',{'pairs':[[results[0]['ru_maxrss_bytes'],results[1]['ru_maxrss_bytes']],[results[3]['ru_maxrss_bytes'],results[2]['ru_maxrss_bytes']]],'pair_order':'first off/on; second on/off (summary pairs normalized off,on)','output_parity':True,'units':'macOS bytes','GC_slab':'not observed in this binary; refer separately frozen instrumented evidence','timing_claim':False,'repetitions':4})

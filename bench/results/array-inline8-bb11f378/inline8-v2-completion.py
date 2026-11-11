# AI-authored setup-only completion of frozen v2 focused ledger.
# Native fixture unchanged; provide its required build paths in external copy.
from pathlib import Path
import importlib.util,subprocess,tempfile,os,shutil,json,hashlib
ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('f',ROOT/'test/inline8-focused.py');f=importlib.util.module_from_spec(spec);spec.loader.exec_module(f)
out=ROOT/'tmp/inline8-frozen-v2';f.verify(out)
parent=Path(tempfile.mkdtemp(prefix='inline8-v2-native-',dir=os.environ.get('TMPDIR','/tmp'))).resolve();repo=parent/'repo';repo.mkdir()
p=subprocess.Popen(['git','archive','HEAD'],cwd=ROOT,stdout=subprocess.PIPE);subprocess.run(['tar','-x','-C',str(repo)],stdin=p.stdout,check=True);p.stdout.close();assert p.wait()==0
for name,h in f.inputs().items():q=repo/name;q.parent.mkdir(parents=True,exist_ok=True);shutil.copyfile(ROOT/name,q);assert f.sha(q)==h
full_source={str(p.relative_to(ROOT)):f.sha(p) for folder in ('src','tools') for p in (ROOT/folder).rglob('*') if p.is_file()}
full_source.update({str(p.relative_to(ROOT)):f.sha(p) for p in (ROOT/'test').glob('*.ben')})
for name,h in full_source.items():assert f.sha(repo/name)==h,name
identity={}
for name in ('test/fixtures/native-continuation.ben','test/fixtures/native-continuation-chain.ben'):
 target=repo/name;hits=sorted({str((a/name).resolve()) for a in target.parents if (a/name).exists()});assert hits==[str(target)];identity[name]=hits
f.save(out/'native-corrected-source-hashes.json',{'full_source':full_source,'profile_identity':identity})
(repo/'build').mkdir();shutil.copyfile(out/'native-bender',repo/'build/bender');(repo/'build/bender').chmod(0o755)
env=dict(f.ENV,BENDER_NO_PROFILE='1',BENDER_LANES='0',XDG_CACHE_HOME=str(out/'cache'),BENDER_AOT_TEST_ROOT=str(out/'aot'),BENDER_NATIVE_EXECUTORS='1')
# AOT compiler command is recorded and carries both intended macros; runtime
# archive is the SAME macro-enabled object, not an ordinary mismatched build.
compiler=parent/'record-cc'
compiler.write_text('#!/usr/bin/env python3\nimport sys,subprocess,json,pathlib\nr=pathlib.Path(__file__).resolve().parent\nargs=["cc","-DBENDER_EXPERIMENTAL_ARRAY_INLINE8","-DBENDER_NATIVE_EXECUTORS"]+sys.argv[1:]\nwith (r/"aot-compiler.jsonl").open("a") as f:f.write(json.dumps(args)+"\\n")\nsys.exit(subprocess.call(args))\n');compiler.chmod(0o755);env['CC']=str(compiler)
# Exact original runtime flags/ABI; archive packages the fresh matching object.
f.run(out,'native-archive-package-attempt2',['ar','rcs',repo/'build/libbender.a',out/'native-runtime.o'],env)
f.run(out,'native-configured-header-attempt2',[repo/'build/bender',repo/'tools/patch-header.ben',repo/'src/include/bender.h',repo/'src/conf/benderconf.h',repo/'build/bender.h'],env)
smoke=parent/'header-link-smoke.c';smoke.write_text('#include <bender.h>\nint main(void){if(bender_init())return 1;bender_deinit();return 0;}\n')
f.run(out,'native-header-link-smoke-build',[compiler,'-O2','-fwrapv','-fno-math-errno','-fno-trapping-math','-DBENDER_AOT_NATIVE_INIT','-I',repo/'build','-I',repo/'src/include',smoke,repo/'build/libbender.a','-lm','-lpthread','-o',parent/'header-link-smoke'],env)
f.run(out,'native-header-link-smoke',[parent/'header-link-smoke'],env)
assert (repo/'tools/callgraph.ben').is_file() and (repo/'tools/mkimage.ben').is_file()
assert '#include "benderconf.h"' not in (repo/'build/bender.h').read_text()
f.save(out/'native-corrected-root-attempt2.json',{'repo':str(repo),'source_inputs':f.inputs(),'CLI_sha256':f.sha(repo/'build/bender'),'runtime_sha256':f.sha(out/'native-runtime.o'),'archive_sha256':f.sha(repo/'build/libbender.a'),'header_sha256':f.sha(repo/'build/bender.h'),'reason':'unchanged fixture hardcodes ./build/bender and AOT archive; no frozen source/test edits'})
# Use explicit journal with actual cwd differing only for native fixed-path leg.
def native_run(name,birth):
 f.verify(out);jp=out/'completion-commands.json';records=json.loads(jp.read_text()) if jp.exists() else []
 argv=[str(repo/'build/bender'),'test/suite-native-array-result.ben'];e=dict(env,BENDER_ARRAY_INLINE8=birth)
 r={'name':name,'argv':argv,'cwd':str(repo),'env':{k:v for k,v in e.items() if k.startswith(('BENDER_','JANET_','XDG_'))},'status':'started'};records.append(r);f.save(jp,records)
 with (out/(name+'.out')).open('wb') as a,(out/(name+'.err')).open('wb') as b:p=subprocess.run(argv,cwd=repo,env=e,stdout=a,stderr=b,timeout=300)
 r.update(exit=p.returncode,status='finished');f.save(jp,records);print(name,p.returncode,flush=True);assert not p.returncode
 for suffix in ('.out','.err'):assert not any(s in (out/(name+suffix)).read_text(errors='replace') for s in ('ERROR: AddressSanitizer','runtime error:','UndefinedBehaviorSanitizer:'))
for birth in ('0','1'):native_run('native-array-attempt2-b'+birth,birth)
f.run(out,'on-worker-lanes',[out/'on-bender','test/suite-array-inline8.ben'],dict(env,BENDER_NATIVE_EXECUTORS='0',BENDER_ARRAY_INLINE8='1',BENDER_LANES='2'))
source=out/'source/bender.c';extra=['-DBENDER_EXPERIMENTAL_ARRAY_INLINE8','-fsanitize=address,undefined','-fno-omit-frame-pointer','-mllvm','-asan-stack=0'];base=f.BASE+extra
fatal=dict(env,BENDER_NATIVE_EXECUTORS='0',ASAN_OPTIONS='detect_leaks=0:abort_on_error=1',UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1')
f.run(out,'asan-on-C-build',base+['-DINLINE8_AMALGAMATION="'+str(source)+'"','test/c/test-array-inline8.c','-lm','-lpthread','-ldl','-o',out/'asan-on-C'],fatal)
for birth in ('0','1'):
 for arena in ('0','1'):f.run(out,'asan-on-C-b'+birth+'-a'+arena,[out/'asan-on-C'],dict(fatal,BENDER_ARRAY_INLINE8=birth,BENDER_GC_ARENA=arena))
f.run(out,'asan-on-runtime-build',base+['-c',source,'-o',out/'asan-on-runtime.o'],fatal)
f.run(out,'asan-on-cli-build',base+['src/mainclient/shell.c',out/'asan-on-runtime.o','-lm','-lpthread','-ldl','-o',out/'asan-on-bender'],fatal)
for birth in ('0','1'):
 for suite in ['suite-array-inline8','suite-array','suite-gc-owner0-barrier','suite-process-heaps','suite-marsh','suite-debug','suite-proc','suite-quantum']:
  f.run(out,'asan-on-'+suite+'-b'+birth,[out/'asan-on-bender','test/'+suite+'.ben'],dict(fatal,BENDER_ARRAY_INLINE8=birth))
f.run(out,'asan-on-worker-lanes',[out/'asan-on-bender','test/suite-array-inline8.ben'],dict(fatal,BENDER_ARRAY_INLINE8='1',BENDER_LANES='2'))
f.verify(out);f.save(out/'focused-complete.json',{'source_frozen':True,'configs':['off','on','asan-on'],'original_setup_failure':'native-array-parity-b0 exit1 missing ./build/bender before AOT','native_corrected_cwd':str(repo),'reused_passed_controls':'unchanged v2 inputs; off/on prior legs retained','completion_journal':'completion-commands.json','all_required_legs_completed':True})

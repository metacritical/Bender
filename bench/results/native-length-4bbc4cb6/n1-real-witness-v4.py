# AI-authored N1 acceptance witness. No workload source edits or timing claims.
from pathlib import Path
import importlib.util,os,subprocess,json,re,hashlib,sys
ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('n1',ROOT/'test/n1-runner.py');n1=importlib.util.module_from_spec(spec);spec.loader.exec_module(n1)
source_runtime=Path(sys.argv[1]).resolve();n1.verify_source(source_runtime)
out=Path(sys.argv[2]).resolve();out.mkdir()
source=Path('/Users/pankajdoharey/Development/Projects/ML/ttfx/janet-port/bin/ttfx-cli.ben')
worktree=source.parent.parent
# Freeze the complete workload source set BEFORE selection; actual loaded
# dependency subset is additionally captured from module/cache after each tool.
def source_set():return {str(p.resolve()):n1.digest(p) for p in sorted(worktree.rglob('*')) if p.is_file() and p.suffix in ('.ben','.c','.h','.json') and '.git' not in p.parts}
frozen=source_set();n1.save(out/'workload-source-set.json',frozen)
fixed=n1.inputs();script_hash=n1.digest(Path(__file__))
def verify():
 n1.verify_source(source_runtime)
 assert n1.inputs()==fixed and source_set()==frozen,'source-set/hash changed before comparison'
 assert n1.digest(Path(__file__))==script_hash
cli=source_runtime/'bender';runtime=source_runtime/'runtime.o'
env=dict(n1.ENV,BENDER_NATIVE_EXECUTORS='1',BENDER_EXECUTOR_LEAF_MIN_CALLS='0')
(out/'cache').mkdir();env['XDG_CACHE_HOME']=str(out/'cache');records=[]
def run(name,args):
 verify();argv=[str(x) for x in args]
 record={'name':name,'argv':argv,'executable_sha256':n1.digest(Path(n1.shutil.which(argv[0]) or argv[0]).resolve()),'environment':env}
 records.append(record);n1.save(out/'commands.json',records)
 with (out/(name+'.out')).open('wb') as stdout,(out/(name+'.err')).open('wb') as stderr:r=subprocess.run(argv,cwd=ROOT,env=env,stdout=stdout,stderr=stderr,timeout=240)
 record['exit']=r.returncode;n1.save(out/'commands.json',records);print(name,r.returncode,flush=True);assert not r.returncode
 verify()
# Tool wrapper changes only dynamic arguments, not tool or workload source.
# module/cache enumerates the ACTUAL imported file paths for each generation.
def tool(name,tool,args):
 wrapper=out/(name+'-driver.ben');deps=out/(name+'-imports.txt')
 quoted=lambda s:json.dumps(str(s))
 wrapper.write_text('(def env (make-env))\n(put env *args* ['+' '.join(quoted(a) for a in [ROOT/tool]+args)+'])\n(dofile '+quoted(ROOT/tool)+' :exit true :env env)\n(def paths (sorted (keys module/cache)))\n(spit '+quoted(deps)+' (string/join paths "\\n"))\n')
 run(name,[cli,wrapper]);paths=deps.read_text().splitlines()
 actual={str(Path(p).resolve()):n1.digest(Path(p)) for p in paths if Path(p).is_file()}
 assert any(str(worktree) in p for p in actual),'no actual workload imports recorded'
 for p,h in actual.items():
  if p.startswith(str(worktree)):assert frozen[p]==h
 n1.save(out/(name+'-import-hashes.json'),actual)
 return actual
selection=tool('select','tools/callgraph.ben',[source,'--emit-native-lib',out/'generated'])
rows=[line.split(maxsplit=1) for line in (out/'generated/native-executors.txt').read_text().splitlines()]
ids=[int(r[0]) for r in rows if len(r)>1 and r[1]=='ctx-frame-string'];assert ids==[92];identity=ids[0]
image_imports=tool('image','tools/mkimage.ben',[source,out/'image.c','--native',out/'generated/native-names.txt'])
wrapper=f'''#include <bender.h>
#include <stdio.h>
#include "{out}/generated/native.c"
static unsigned long long attached;
static void witness_deinit(void) {{ attached=bender_native_stat(BENDER_NATIVE_STAT_ATTACH_ATTACHED); bender_deinit(); }}
static void witness_dump(void) {{ fprintf(stderr,"N1_REAL id={identity} entries=%llu attempts=%llu attached=%llu words=%d\\n",(unsigned long long)nx_{identity}_entries,(unsigned long long)nx_{identity}_ops,attached,nx_{identity}_code.length); for(int p=0;p<nx_{identity}_code.length;p++) if((nx_{identity}_code.words[p]&127)==JOP_LENGTH)fprintf(stderr,"N1_LEN pc=%d word=%08x retired=%llu overflow=%u\\n",p,nx_{identity}_code.words[p],(unsigned long long)nx_{identity}_retired[p],nx_{identity}_retired_overflow[p]); }}
#define main witness_image_main
#define bender_deinit witness_deinit
#include "{out}/image.c"
#undef main
#undef bender_deinit
int main(int argc,char **argv) {{ atexit(witness_dump); return witness_image_main(argc,argv); }}
''';(out/'wrapper.c').write_text(wrapper)
flags=['-O2','-g','-ffp-contract=off','-DBENDER_NATIVE_EXECUTORS','-DBENDER_NATIVE_RETIRE_CENSUS=1','-DBENDER_AOT_NATIVE_INIT']
immutable={str(p):n1.digest(p) for p in [out/'wrapper.c',out/'image.c']+sorted((out/'generated').glob('*')) if p.is_file()}
n1.save(out/'generated-before-compile.json',immutable)
def generated_verify():
 for p,h in immutable.items():assert n1.digest(Path(p))==h
cc=n1.compiler(os.environ.get('CC','cc'));n1.save(out/'compiler.json',cc)
generated_verify();run('build',cc['argv']+['-std=c99','-Isrc/include','-Isrc/conf']+flags+[out/'wrapper.c',runtime,'-lm','-lpthread','-ldl','-o',out/'image'])
image_hash=n1.digest(out/'image');n1.save(out/'image-binary.json',{'sha256':image_hash})
generated_verify();assert n1.digest(out/'image')==image_hash
run('execute',[out/'image','--seed','42','--text','HELLO','--dump-frames','--max-frames','400','decrypt'])
# Fresh VM counterpart, same CLI inputs. Not a timing measurement.
run('control',[cli,source,'--seed','42','--text','HELLO','--dump-frames','--max-frames','400','decrypt'])
verify();generated_verify()
control=(out/'control.out').read_bytes();assert (out/'execute.out').read_bytes()==control
assert n1.digest(out/'execute.out')=='c0110a1a41194d5f32f7cf9b4606a2b3d110ef10808da48b879ac729fac727da'
err=(out/'execute.err').read_text();assert re.search(r'^frames=400$',err,re.M)
real=re.search(r'N1_REAL id=(\d+) entries=(\d+) attempts=(\d+) attached=(\d+) words=(\d+)',err);assert real
assert int(real[1])==92 and int(real[2])>0 and int(real[5])==313
lens=[(int(p),w,int(r),int(o)) for p,w,r,o in re.findall(r'N1_LEN pc=(\d+) word=([0-9a-f]+) retired=(\d+) overflow=(\d+)',err)]
expected=[(34,'0012133f',406,0),(38,'0014133f',6,0),(60,'0012143f',401,0),(83,'0018173f',405,0),(91,'0018193f',400,0),(95,'00181b3f',0,0)]
assert lens==expected and sum(r for _,_,r,_ in lens)==1618
assert all(r>1 and o==0 for p,w,r,o in lens if p!=95)
assert 'native executor registration refused id=437' in err # retain unrelated refusal
assert len(rows)==371 # historical before selection was 370; no global-work attribution
n1.save(out/'result.json',{'descriptor':92,'entries':int(real[2]),'attempts_not_retirements':int(real[3]),'lazy_attached_not_total_association':int(real[4]),'length_pcs':lens,'completion_frames':400,'stdout_sha256':n1.digest(out/'execute.out'),'source':str(source),'workload_source_set':frozen,'actual_selection_imports':selection,'actual_image_imports':image_imports,'flags':flags,'runtime_sha256':n1.digest(runtime),'emitter_sha256':n1.digest(ROOT/'tools/loop-executor.ben'),'image_sha256':image_hash,'manifest_count':len(rows),'historical_manifest_count':370,'limitations':'Selection 370->371 prevents attributing global work/time to LEN. No speed/allocation claim. PC95 unhit. Lazy attach0 is not no association.'})
print(lens)

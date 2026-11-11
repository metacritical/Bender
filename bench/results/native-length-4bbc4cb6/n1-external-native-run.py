# AI-authored corrected-topology native-suite gate launch; preserve all evidence.
from pathlib import Path
import importlib.util,json,os,hashlib
ROOT=Path(__file__).resolve().parents[1];OUT=ROOT/'tmp/n1-gates-4bbc4cb6-v2'
spec=importlib.util.spec_from_file_location('gate',ROOT/'tmp/n1-gate-run-v2.py');g=importlib.util.module_from_spec(spec);spec.loader.exec_module(g)
info=json.loads((OUT/'external-native-root.json').read_text());repo=Path(info['repo']);parent=Path(info['parent'])
env={k:v for k,v in g.ENV.items() if not k.startswith(('BENDER_','JANET_'))}
env.update(BENDER_LANES='0',XDG_CACHE_HOME=str(parent/'cache'),BENDER_AOT_TEST_ROOT=str(parent/'aot'),ASAN_OPTIONS='detect_leaks=0:abort_on_error=1',UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1')
# Full native suite includes explicit PGO. Driver does not globally disable
# profiling; stock script's own export is preserved (explicit collector works).
assert 'BENDER_NO_PROFILE' not in env
for recorded,hits in info['identity_proof'].items():
 target=repo/recorded;actual=sorted({str((a/recorded).resolve()) for a in target.parents if (a/recorded).exists()});assert actual==hits and len(actual)==1
assert hashlib.sha256((repo/'tools/loop-executor.ben').read_bytes()).hexdigest()=='cef4909514a07e35786194aa0a7a7d2fab7f15347ffd1c3bd9ff092f39e70e52'
g.run('external-native-build',['make','-j1','NATIVE_EXECUTORS=1','all'],repo,env=env,timeout=600)
(OUT/'external-native-products.json').write_text(json.dumps({str(p.relative_to(repo)):hashlib.sha256(p.read_bytes()).hexdigest() for p in (repo/'build/bender',repo/'build/libbender.a',repo/'build/c/bender.c')},indent=2)+'\n')
script=OUT/'native-executor-fatal-equivalent.sh'
assert hashlib.sha256(script.read_bytes()).hexdigest()==json.loads((OUT/'native-equivalent-provenance.json').read_text())['equivalent_sha256']
g.run('external-native-suite',['sh',str(script)],repo,env=env,timeout=1200)
(OUT/'external-native-complete.json').write_text(json.dumps({'suite_exit':0,'root':str(repo),'source_commit':info['source_commit'],'topology_unique':True},indent=2)+'\n')

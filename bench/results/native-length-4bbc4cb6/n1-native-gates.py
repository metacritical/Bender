# AI-authored transparent serial native gate driver. No source/test edits.
from pathlib import Path
import importlib.util,os,json,subprocess,hashlib,sys
ROOT=Path(__file__).resolve().parents[1];OUT=ROOT/'tmp/n1-gates-4bbc4cb6-v2';repo=OUT/'native'
spec=importlib.util.spec_from_file_location('gate',ROOT/'tmp/n1-gate-run-v2.py');g=importlib.util.module_from_spec(spec);spec.loader.exec_module(g)
ENV={k:v for k,v in g.ENV.items() if not k.startswith(('BENDER_','JANET_'))}
ENV.update(BENDER_NO_PROFILE='1',BENDER_LANES='0',XDG_CACHE_HOME=str(OUT/'native-cache'),BENDER_AOT_TEST_ROOT=str(OUT/'native-aot'),ASAN_OPTIONS='detect_leaks=0:abort_on_error=1',UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1')
def run(name,argv,timeout=600):g.run(name,argv,repo,env=ENV,timeout=timeout)
run('native-build',['make','-j1','NATIVE_EXECUTORS=1','all'])
products={str(p.relative_to(repo)):hashlib.sha256(p.read_bytes()).hexdigest() for p in (repo/'build/bender',repo/'build/libbender.a',repo/'build/libbender.dylib',repo/'build/c/bender.c')}
(OUT/'native-products.json').write_text(json.dumps(products,indent=2)+'\n')
# Explicit N1 ordinary runner is native-on and records its own source-fresh
# runtime, flags, ABI, immutable generated C and executable hashes.
ENV['N1_OUT']=str(OUT/'n1-native-focused')
run('n1-native-focused',['sh','test/suite-native-length.sh'],timeout=600)
ENV.pop('N1_OUT')
# Standalone existing forced-quantum proof.
run('native-forced-quantum',['sh','test/suite-forced-quantum.sh'])
# Use the stock native executor script's exact tests and configurations, but
# macOS fatal ASan requires the preapproved fiber-stack-switch exclusion.
# This is a clearly labeled equivalent script, never called a stock run.
script=(repo/'test/suite-native-executor.sh').read_text()
old='build_case sanitized -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -fsanitize=address,undefined -fno-omit-frame-pointer'
assert script.count(old)==1
new=old+' -mllvm -asan-stack=0'
equivalent=OUT/'native-executor-fatal-equivalent.sh';equivalent.write_text(script.replace(old,new))
(OUT/'native-equivalent-provenance.json').write_text(json.dumps({'stock_sha256':hashlib.sha256(script.encode()).hexdigest(),'equivalent_sha256':hashlib.sha256(equivalent.read_bytes()).hexdigest(),'only_substitution':[old,new],'reason':'preapproved macOS ASan fiber-stack-switch exclusion; heap/global ASan and UBSan fatal remain enabled','ASAN_OPTIONS':ENV['ASAN_OPTIONS'],'UBSAN_OPTIONS':ENV['UBSAN_OPTIONS']},indent=2)+'\n')
run('native-executor-fatal-equivalent',['sh',str(equivalent)],timeout=1200)
(OUT/'native-suite-complete.json').write_text(json.dumps({'native_build':True,'N1_native_on':True,'forced_quantum':True,'matrix':'stock cases with documented sanitizer compile suffix only'},indent=2)+'\n')

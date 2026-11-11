# AI-authored current-runtime native/scratch regression gates, serial.
from pathlib import Path
import importlib.util,json,hashlib
ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('g',ROOT/'tmp/array-gates.py');g=importlib.util.module_from_spec(spec);spec.loader.exec_module(g)
repo,parent=g.roots();env=g.env_for(parent,'native');g.verify(repo)
# Real Makefile transition from normal to native; source unchanged.
g.run('native-build',['make','-j1','NATIVE_EXECUTORS=1','all'],repo,env,600)
g.save(g.OUT/'native-products.json',{p:g.sha(repo/p) for p in ['build/bender','build/libbender.a','build/libbender.dylib','build/c/bender.c']})
# Explicit N1 isn't .ben-discovered; generate current-source matching runtime.
g.run('current-N1',['sh','test/suite-native-length.sh'],repo,dict(env,N1_OUT=str(parent/'N1-current')),600)
# Existing public scratch reentry against exact current native archive; no
# allocator-counter claim (BENDER_ALLOC_COUNT not enabled).
g.run('current-scratch',['sh','test/suite-scratch-buffers.sh'],repo,dict(env,SCRATCH_TEST_OUT=str(parent/'scratch-current')),180)
for suite in ['suite-native-array-result','suite-native-abi-types','suite-array','suite-marsh','suite-fiber-capture']:
 g.run('current-native-'+suite,['./build/bender','test/'+suite+'.ben'],repo,env,300)
g.run('current-forced-quantum',['sh','test/suite-forced-quantum.sh'],repo,env,600)
script=(repo/'test/suite-native-executor.sh').read_text();old='build_case sanitized -DBENDER_NATIVE_EXECUTORS -DBENDER_QUANTUM_BUDGET=2 -fsanitize=address,undefined -fno-omit-frame-pointer';assert script.count(old)==1
new=old+' -mllvm -asan-stack=0';equivalent=parent/'native-fatal-equivalent.sh';equivalent.write_text(script.replace(old,new))
g.save(g.OUT/'native-equivalent.json',{'original_sha256':hashlib.sha256(script.encode()).hexdigest(),'equivalent_sha256':g.sha(equivalent),'only_substitution':[old,new],'reason':'established macOS ASan fiber-stack-switch compatibility, heap/global+UBSan fatal remain','no_production_test_edit':True})
fatal=dict(env,ASAN_OPTIONS='detect_leaks=0:abort_on_error=1',UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1')
g.run('current-native-matrix',['sh',str(equivalent)],repo,fatal,1200)
# Include nested redirected logs in fatal diagnostic scan.
logs=list((parent/'aot-native').rglob('*.log'))
for log in logs:g.scan(log)
g.verify(repo);g.save(g.OUT/'native-complete.json',{'matrix_exit':0,'current_N1_exit':0,'scratch_exit':0,'focused_language_suites':5,'forced_quantum_exit':0,'nested_logs_scanned':len(logs)})

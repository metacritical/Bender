# AI-authored evidence-preserving equivalent of native-executor-build-mode.sh.
# Same plain/native/plain transition, same-mode refresh, AOT refusal/entry gates;
# uses serial make -j1 and keeps every log/product rather than deleting root.
from pathlib import Path
import importlib.util,os,json,hashlib
ROOT=Path(__file__).resolve().parents[1];OUT=ROOT/'tmp/n1-gates-4bbc4cb6-v2';repo=Path(json.loads((OUT/'external-buildmode-root.json').read_text())['repo']);evidence=OUT/'buildmode-evidence';evidence.mkdir()
spec=importlib.util.spec_from_file_location('gate',ROOT/'tmp/n1-gate-run-v2.py');g=importlib.util.module_from_spec(spec);spec.loader.exec_module(g)
env={k:v for k,v in g.ENV.items() if not k.startswith(('BENDER_','JANET_'))}
env.update(BENDER_NO_PROFILE='1',BENDER_LANES='0',XDG_CACHE_HOME=str(OUT/'buildmode-cache'),BENDER_AOT_TEST_ROOT=str(OUT/'buildmode-aot'))
for p in ('buildmode-cache','buildmode-aot'):(OUT/p).mkdir()
products=['build/bender.o','build/shell.o','build/bender','build/libbender.a','build/libbender.dylib']
previous=None;records=[]
for i,mode in enumerate(('plain','native','plain')):
 label='buildmode-'+str(i)+'-'+mode
 make=['make','-j1']+(['NATIVE_EXECUTORS=1'] if mode=='native' else [])
 g.run(label+'-build',make,repo,env=env,timeout=600)
 current=[(repo/p).stat().st_mtime_ns for p in products]
 if previous:assert all(b>a for a,b in zip(previous,current)), 'mode switch failed to refresh all products'
 previous=current
 assert (repo/'build/.native-executors-mode').read_text().strip()==('enabled' if mode=='native' else 'disabled')
 repeated=['build/.native-executors-mode']+products
 before=[(repo/p).stat().st_mtime_ns for p in repeated]
 g.run(label+'-repeat',make,repo,env=env,timeout=600)
 assert before==[(repo/p).stat().st_mtime_ns for p in repeated]
 image=evidence/('image-'+str(i)+'-'+mode)
 g.run(label+'-aot',['./build/bender','--aot','test/fixtures/native-executor.ben','--native','--no-auto-pgo','-o',str(image)],repo,env=dict(env,BENDER_NATIVE_EXECUTORS='1'),timeout=600)
 # Refusal is an intentional negative: record exact expected nonzero rather
 # than passing it to the fail-on-nonzero ordinary gate helper.
 import subprocess
 with (evidence/(label+'-image.log')).open('wb') as log:r=subprocess.run([str(image)],cwd=repo,env=env,stdout=log,stderr=log,timeout=180)
 text=(evidence/(label+'-image.log')).read_text()
 if mode=='native':assert r.returncode==0 and 'frame executors' in text and 'image shared-stack resumes: passed' in text
 else:assert r.returncode!=0 and 'runtime was built WITHOUT BENDER_NATIVE_EXECUTORS' in text
 records.append({'mode':mode,'image_exit':r.returncode,'expected_refusal':mode!='native','image_sha256':hashlib.sha256(image.read_bytes()).hexdigest(),'product_hashes':{p:hashlib.sha256((repo/p).read_bytes()).hexdigest() for p in products},'product_mtime_ns':current,'same_mode_no_rebuild':True})
 (evidence/'results.json').write_text(json.dumps(records,indent=2)+'\n')
print('buildmode plain/native/plain plus unchanged-mode repeats and AOT registration/refusal passed')

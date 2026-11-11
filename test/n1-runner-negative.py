#!/usr/bin/env python3
"""AI-authored negatives against the actual N1 runner. Not native proof."""
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('n1_runner',ROOT/'test/n1-runner.py')
n1=importlib.util.module_from_spec(spec);spec.loader.exec_module(n1)
source=Path(sys.argv[1]).resolve()
n1.verify_source(source)
root=Path(tempfile.mkdtemp(prefix='n1-negatives-',dir=ROOT/'tmp'))
print(root,flush=True)
results=[]

def invoke(name,argv,expected,diagnostic=None,env=None):
    with (root/(name+'.log')).open('wb') as log:
        result=subprocess.run(argv,cwd=ROOT,env=env or n1.ENV,stdout=log,stderr=log)
    text=(root/(name+'.log')).read_text()
    assert result.returncode==expected,(name,result.returncode,text)
    if diagnostic: assert diagnostic in text,(name,text)
    results.append({'case':name,'argv':[str(x) for x in argv],'exit':result.returncode,'diagnostic':diagnostic})
    n1.save(root/'results.json',results)

# Prepare once with verified real runtime/generated C. Every negative copies
# this immutable generated input; no real source or runtime is altered.
prepared=root/'prepared'
invoke('prepare',[sys.executable,'test/n1-runner.py','prepare','--source',str(source),'--out',str(prepared)],0)
for case in ('stale-source','tampered-runtime','tampered-cli','tampered-generated'):
    attempt=root/case;shutil.copytree(prepared,attempt)
    private_source=root/(case+'-source');shutil.copytree(source,private_source)
    manifest=json.loads((attempt/'prepared.json').read_text());manifest['source']=str(private_source)
    if case=='stale-source':
        provenance=json.loads((private_source/'n1-provenance.json').read_text())
        provenance['inputs']['src/include/bender.h']='0'*64
        n1.save(private_source/'n1-provenance.json',provenance)
        diagnostic='source/header/config/test hash mismatch'
    elif case in ('tampered-runtime','tampered-cli'):
        artifact=private_source/('runtime.o' if case=='tampered-runtime' else 'bender')
        with artifact.open('ab') as stream:stream.write(b'AI-authored tamper negative\n')
        diagnostic='generated hash mismatch'
    else:
        (attempt/'length.c').chmod(0o644)
        with (attempt/'length.c').open('a') as stream:stream.write('\n/* intentional generated-C tamper */\n')
        diagnostic='prepared generated hash mismatch'
    n1.save(attempt/'prepared.json',manifest)
    invoke(case,[sys.executable,'test/n1-runner.py','execute','--out',str(attempt)],1,diagnostic)
    assert not (attempt/'native-length').exists()
    assert not (attempt/'native-length-differential').exists()
    assert not (attempt/'native-length-build.out').exists()

# Truthfully label compiler wrapper in prepared manifest. Source was generated
# by the real compiler; wrapper changes fixture compilation ONLY. Execute the
# actual ordinary shell runner to prove 37 propagates and later fixture absent.
wrapper=root/'compiler-wrapper'
wrapper.write_text('''#!/usr/bin/env python3
import pathlib,sys
root=pathlib.Path(__file__).resolve().parent
if sys.argv[1:]==['--version']:
    print('AI-authored N1 runner exit37 negative wrapper; not a real compiler');sys.exit(0)
args=sys.argv[1:];out=pathlib.Path(args[args.index('-o')+1])
with (root/'compile-fixtures.log').open('a') as log:log.write(out.name+'\\n')
if out.name!='native-length':
    (root/'unexpected-later-fixture').write_text(out.name);sys.exit(91)
out.write_text('#!/bin/sh\\nprintf "intentional N1 runner failure\\\\n"\\nexit 37\\n');out.chmod(0o700)
''');wrapper.chmod(0o700)
# Shell run prepares a new directory, using verified real CLI/runtime and the
# explicitly named test-only wrapper. No weakened production verifier or hook.
env=dict(n1.ENV,CC=str(wrapper),N1_SOURCE=str(source),N1_OUT=str(root/'exit37'))
invoke('exit37',['sh','test/suite-native-length.sh'],37,env=env)
assert (root/'compile-fixtures.log').read_text().splitlines()==['native-length']
assert not (root/'unexpected-later-fixture').exists()
assert not (root/'exit37/native-length-differential').exists()
assert not (root/'exit37/native-length-differential-build.out').exists()
assert 'intentional N1 runner failure' in (root/'exit37/native-length.out').read_text()
# Existing output roots are never reused.
env=dict(n1.ENV,N1_SOURCE=str(source),N1_OUT=str(root/'exit37'))
invoke('existing-output',['sh','test/suite-native-length.sh'],1,'File exists',env)
print('AI-authored actual N1 runner freshness negatives and exit37/later-fixture absence passed:',root)

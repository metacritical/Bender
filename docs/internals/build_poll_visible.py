#!/usr/bin/env python3
"""AI-authored same-runtime off/split cohort and activation probes; no timing."""
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT=Path(__file__).resolve().parents[2]
HERE=Path(__file__).resolve().parent
OUT=HERE/'aot-poll-visible'
OUT.mkdir(exist_ok=True)

def sha(p): return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def command(cmd,env,log):
    p=subprocess.run(list(map(str,cmd)),env=env,capture_output=True)
    Path(log).write_bytes(p.stdout+p.stderr)
    assert not p.returncode,(cmd,log)
    return p

def main():
    scratch=Path(tempfile.mkdtemp(prefix='poll-visible-failclosed-',dir='/tmp'))
    print(scratch,flush=True)
    env=dict(os.environ,BENDER_NO_PROFILE='1',LC_ALL='C',BENDER_TOOLS=str(ROOT/'tools'),BENDER_NATIVE_EXECUTORS='1',BENDER_NATIVE_NUMERIC_LOOP='0',BENDER_NATIVE_SCALAR_LOOP='0',XDG_CACHE_HOME=str(scratch/'cache'))
    bender=ROOT/'build/bender'; lib=ROOT/'build/libbender.a'
    manifest={'schema':1,'authorship':'AI-authored under user direction','frozen':False,'scratch':str(scratch),'intervention':'same-effect invocation-local poll view','revision':'failclosed-v2','supersedes_scratch':'/tmp/poll-visible-h9rpz5rt','cleared_for_timing':False,
      'runtime_sha256':sha(lib),'builder_sha256':sha(bender),'settings':{k:v for k,v in env.items() if k.startswith(('BENDER','LC_ALL','XDG'))},'workloads':[]}
    specs=[('mandelbrot','bench/benchmarksgame/mandelbrot.ben',[200,1600],1600),('reduction','docs/internals/aot-poll-reduction.ben',[100,1000000],1000000)]
    for name,src,sizes,measure in specs:
        source=ROOT/src
        if name=='reduction':
            # Preserve existing fixture initialization in interpreter AND AOT;
            # imports otherwise execute its print only during image building.
            driver=source.read_text()
            driver='\n'.join(line for line in driver.splitlines() if not line.startswith('(import ')).replace('loops/branch-weighted','branch-weighted')
            source=scratch/'reduction-source.ben'
            source.write_text((ROOT/'test/fixtures/native-scalar-loop.ben').read_text()+'\n'+driver+'\n')
        workload={'name':name,'source':str(source),'source_sha256':sha(source),'arms':[],'classification':'ordinary full PBM' if name=='mandelbrot' else 'preexisting unrelated branch-weighted reduction'}
        oracles={}
        for n in sizes:
            p=command([bender,source,str(n)],env,scratch/f'{name}-oracle-{n}.log')
            oracles[n]=p.stdout
            (scratch/f'{name}-oracle-{n}.stdout').write_bytes(p.stdout)
        if name=='mandelbrot': assert oracles[200]==(ROOT/'bench/benchmarksgame/expected/mandelbrot.200.out').read_bytes()
        for arm in ['control','visible']:
            directory=scratch/name/arm; directory.mkdir(parents=True)
            setting=dict(env,BENDER_NATIVE_PC0_ENTRY='1',BENDER_NATIVE_MANDEL_REGION='resident' if name=='mandelbrot' else 'off',BENDER_NATIVE_POLL_VISIBLE=str(int(arm=='visible')))
            binary=directory/'image'
            cmd=[bender,'--aot',source,'--native','--no-auto-pgo','-o',binary]
            command(cmd,setting,directory/'build.log')
            native=directory/'image-native/native.c'; image=directory/'image.c'
            # Registry name order in independently generated images is not
            # deterministic. Link BOTH arms against the control image bytes.
            if arm=='control': shared_image=image
            image=shared_image
            cmd=['/usr/bin/clang','-O3','-fwrapv','-fno-math-errno','-fno-trapping-math','-ffp-contract=off','-w','-DBENDER_AOT_NATIVE_INIT','-I',ROOT/'build','-I',ROOT/'src/include',image,native,lib,'-lm','-lpthread','-o',binary]
            command(cmd,setting,directory/'matched-link.log')
            asm=command(['/usr/bin/otool','-tvV',binary],env,directory/'linked.asm').stdout.decode()
            command(['/usr/bin/nm','-an',binary],env,directory/'symbols.txt')
            checks=[]
            for n in sizes:
                p=command([binary,str(n)],env,directory/f'parity-{n}.log')
                assert p.stdout==oracles[n],(name,arm,n)
                checks.append({'n':n,'bytes':len(p.stdout),'stdout_sha256':hashlib.sha256(p.stdout).hexdigest()})
            symbols=re.findall(r'^(_nx_\d+_pc0):$',asm,re.M)
            activation=[]
            if True:
                assert symbols,(name,'no linked PC0 clone')
                code=native.read_text()
                ids=re.findall(r'BenderNativeStep nx_(\d+)_pc0\(',code)
                # Compile a distinct probe with the exact emitted C and a hook;
                # do not alter or time the frozen candidate.
                probe='''static unsigned long long pc0_hits,resume_hits,region_hits;
#define BENDER_NATIVE_MANDEL_HOOK() (++region_hits)
#define BENDER_NATIVE_PC0_HOOK() (++pc0_hits)
#define BENDER_NATIVE_RESUME_HOOK() (++resume_hits)
'''+code+'''
static void pc0_report(void) { fprintf(stderr,"PC0_ACTIVATION fast=%llu resume=%llu region=%llu\\n",pc0_hits,resume_hits,region_hits); }
__attribute__((constructor)) static void pc0_setup(void) { atexit(pc0_report); }
'''
                probe_c=directory/'activation.c';probe_c.write_text(probe)
                probe_binary=directory/'activation'
                cc=['/usr/bin/clang','-O3','-fwrapv','-fno-math-errno','-fno-trapping-math','-ffp-contract=off','-w','-DBENDER_AOT_NATIVE_INIT','-I',ROOT/'build','-I',ROOT/'src/include',image,probe_c,lib,'-lm','-lpthread','-o',probe_binary]
                command(cc,env,directory/'activation-build.log')
                n=measure; p=command([probe_binary,str(n)],env,directory/'activation.log');assert p.stdout==oracles[n]
                counts=re.search(rb'PC0_ACTIVATION fast=(\d+) resume=(\d+) region=(\d+)',p.stderr);assert counts and int(counts[1])>0
                for symbol in symbols:
                    body=re.search(re.escape(symbol)+r':\n(.*?)(?=\n_[^\n]+:\n)',asm,re.S)[1]
                    activation.append({'symbol':symbol,'listing_lines':len(body.splitlines()),'poll_helper_calls':len(re.findall(r'\tbl\t_bender_native_poll(?:\s|$)',body)), 'poll_view_calls':body.count('_bender_native_poll_view'),'indirect_branches':len(re.findall(r'\tbr\t',body))})
                activation={'probe_n':n,'fast_entries':int(counts[1]),'resume_entries':int(counts[2]),'region_visits':int(counts[3]),'emitted_ids':ids,'linked_clones':activation,'probe_build_command':list(map(str,cc)),'probe_binary':str(probe_binary)}
            workload['arms'].append({'name':arm,'path':str(binary),'argv':[str(measure)],'sha256':sha(binary),'binary_bytes':binary.stat().st_size,'stdout_sha256':hashlib.sha256(oracles[measure]).hexdigest(),'expected_stdout':str(scratch/f'{name}-oracle-{measure}.stdout'),'build_command':list(map(str,cmd)),'emission_setting':setting['BENDER_NATIVE_POLL_VISIBLE'],'native_c':str(native),'native_sha256':sha(native),'image_c':str(image),'image_sha256':sha(image),'parity':checks,'activation':activation,'assembly':str(directory/'linked.asm')})
            print(name,arm,'OK',flush=True)
        # Same workload image and runtime; resume body differs only by
        # structural local poll-view declaration/macro, tested independently.
        assert workload['arms'][0]['image_sha256']==workload['arms'][1]['image_sha256']
        manifest['workloads'].append(workload)
    manifest['frozen']=True
    manifest['input_hashes']={str(ROOT/p):sha(ROOT/p) for p in ['tools/loop-executor.ben','tools/native-pc0-entry.ben','tools/native-mandel-region.ben','src/include/bender-native-poll.h','src/core/native_poll_view.c','build/libbender.a','build/bender.h']}
    (OUT/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
    (scratch/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
    print('FROZEN',OUT/'manifest.json',flush=True)

if __name__=='__main__': main()

#!/usr/bin/env python3
"""AI-authored emission-only reuse audit; never modifies frozen study or times."""
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
OUT = Path(__file__).resolve().parent / 'mandel-residency-reuse'
SOURCES = ['bench/cross-runtime/num-kernel.ben',
           'bench/benchmarksgame/spectralnorm.ben',
           'bench/benchmarksgame/nbody.ben',
           'bench/cross-runtime/executor-eligibility.ben']
WITNESS = [555,811,1067,1325,84149795,1115678,50529546,33687306,
           33753098,133419,134810122,17433094,117770248,525062,
           50530314,33688074,168298758,67700770,133150,796,
           17040389,4294962716,1027]

def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def main():
    scratch = Path(tempfile.mkdtemp(prefix='mandel-reuse-', dir='/tmp'))
    env = dict(os.environ, BENDER_NO_PROFILE='1', BENDER_NATIVE_EXECUTORS='1',
               BENDER_NATIVE_PC0_ENTRY='1', BENDER_NATIVE_MANDEL_REGION='resident',
               BENDER_NATIVE_NUMERIC_LOOP='0', BENDER_NATIVE_SCALAR_LOOP='0',
               XDG_CACHE_HOME=str(scratch/'cache'))
    result = {'schema':1,'authorship':'AI-authored emission-only audit',
              'scratch':str(scratch),'builder_sha256':sha(ROOT/'build/bender'),
              'proof_module_sha256':sha(ROOT/'tools/native-mandel-region.ben'),
              'sources':[],'production_changes':False,'timings':False}
    for relative in SOURCES:
        source = ROOT/relative
        destination = scratch/source.stem
        command = [str(ROOT/'build/bender'), str(ROOT/'tools/callgraph.ben'),
                   str(source),'--emit-native-lib',str(destination)]
        proc = subprocess.run(command,env=env,capture_output=True)
        (scratch/(source.stem+'.log')).write_bytes(proc.stdout+proc.stderr)
        assert proc.returncode == 0, (relative,proc.stderr.decode())
        native = destination/'native.c'
        code = native.read_text()
        names = (destination/'native-executors.txt').read_text().splitlines()
        descriptors = []
        for identifier, words in re.findall(r'static const uint32_t nx_(\d+)_words\[\] = \{([^}]+)\};',code):
            values = [int(value) for value in words.split(',')]
            differences = [i for i,(a,b) in enumerate(zip(values,WITNESS)) if a != b]
            descriptors.append({'id':int(identifier),'words':values,
                                'word_count':len(values),
                                'first_differing_pc':differences[0] if differences else None,
                                'exact_words':values==WITNESS,
                                'pc0_split':f'BenderNativeStep nx_{identifier}_pc0(' in code})
        hits = code.count('BENDER_NATIVE_MANDEL_HOOK();')
        assert hits == 0, 'unexpected shared region acceptance requires review'
        result['sources'].append({'source':relative,'source_sha256':sha(source),
                                  'command':command,'native_sha256':sha(native),
                                  'native_c':str(native),'executors':names,
                                  'descriptors':descriptors,'shared_region_sites':hits})
    result['num_kernel_original_domain'] = []
    for n in [40,200,400,1600]:
        nx = sum(-2.0 <= x/40.0-2.0 <= 2.0 for x in range(n))
        ny = sum(-2.0 <= y/40.0-1.5 <= 2.0 for y in range(n))
        result['num_kernel_original_domain'].append({'n':n,'within_domain':nx*ny,
                  'total':n*n,'fraction':nx*ny/(n*n)})
    OUT.mkdir(exist_ok=True)
    (OUT/'audit.json').write_text(json.dumps(result,indent=2)+'\n')
    (scratch/'audit.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps({'scratch':str(scratch),'shared_region_sites':0,
                      'audit':str(OUT/'audit.json')},indent=2))


if __name__ == '__main__':
    main()

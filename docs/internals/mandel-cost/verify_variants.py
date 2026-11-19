#!/usr/bin/env python3
"""AI-authored non-timing direct-executor and linked-code verification.
Builds ONLY separate test executables; never modifies frozen variant binaries.
"""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys

HERE = Path(__file__).resolve().parent
HARNESS = r'''
/* AI-authored diagnostic harness; replaces only poll in this test process. */
#define bender_native_poll diag_poll
static int diag_fast, diag_resume;
#include "instrumented.c"
#undef bender_native_poll
static int polls, trip, mutate;
static Bender limit_value;
int diag_poll(int condition) {
    if (!condition) return 0;
    polls++;
    if (mutate && polls == 1) limit_value = bender_wrap_number(3);
    return trip && polls == trip;
}
typedef struct { BenderStackFrame header; Bender slots[11]; } TestStack;
typedef struct { Bender values[11]; int pc, result, polls; } Outcome;
static BenderFuncDef def;
static BenderFunction *fn;
static BenderFuncEnv env;
static Outcome execute(int reference, double cr, double ci, int start, int badparam, int badlimit, int invalidenv, int threshold, int mutation) {
    TestStack stack = {0}; BenderFiber f = {0};
    stack.header.func = fn;
    for (int k=0;k<11;k++) stack.slots[k] = bender_wrap_number(777);
    stack.slots[0] = badparam ? bender_wrap_nil() : bender_wrap_number(cr);
    stack.slots[1] = bender_wrap_number(ci);
    limit_value = badlimit ? bender_wrap_nil() : bender_wrap_number(50);
    env.length = invalidenv ? 0 : 1;
    f.data = (Bender *)&stack; f.frame = BENDER_FRAME_SIZE;
    uint32_t *pc = def.bytecode + start;
    polls = 0; trip = threshold; mutate = mutation;
    Outcome out;
    out.result = reference ? nx_1_resume(&f,&def,&pc) : nx_1(&f,&def,&pc);
    out.pc = (int)(pc-def.bytecode); out.polls = polls;
    memcpy(out.values,stack.slots,sizeof out.values);
    return out;
}
static void equal(const char *name, Outcome a, Outcome b) {
    if (a.result != b.result || a.pc != b.pc || a.polls != b.polls || memcmp(a.values,b.values,sizeof a.values)) {
        fprintf(stderr,"FAIL %s result %d/%d pc %d/%d polls %d/%d\n",name,a.result,b.result,a.pc,b.pc,a.polls,b.polls); exit(1);
    }
}
int main(void) {
    if (bender_init()) return 2;
    def.bytecode = (uint32_t *)nx_1_words; def.environments_length = 1;
    fn = calloc(1,sizeof(BenderFunction)+sizeof(BenderFuncEnv *));
    fn->def = &def; fn->envs[0] = &env;
    env.offset = 0; env.as.values = &limit_value;
    int count=0;
    /* Exercise fast path even for relaxing/reverse controls. */
    execute(0,0,0,0,0,0,0,0,0);
    /* P intentionally changes polling. Q intentionally changes exits. */
#if !DIAG_P && !DIAG_Q
    const double points[][2] = {{0,0},{-1,0},{-1.5,-1},{0.5,0.5},{2,2},{100,1},{NAN,0}};
    for (int k=0;k<7;k++) for (int threshold=0;threshold<4;threshold++) {
        equal("numeric/poll-spill",execute(1,points[k][0],points[k][1],0,0,0,0,threshold,0),execute(0,points[k][0],points[k][1],0,0,0,0,threshold,0)); count++;
    }
    equal("bad-parameter",execute(1,0,0,0,1,0,0,0,0),execute(0,0,0,0,1,0,0,0,0)); count++;
    equal("bad-limit",execute(1,0,0,0,0,1,0,0,0),execute(0,0,0,0,0,1,0,0,0)); count++;
    equal("invalid-env",execute(1,0,0,0,0,0,1,0,0),execute(0,0,0,0,0,0,1,0,0)); count++;
#endif
    /* Arbitrary-PC resumption always delegates to the untouched executor. */
    for (int pc=1;pc<=22;pc++) {
        equal("arbitrary-PC",execute(1,0,0,pc,0,0,0,2,0),execute(0,0,0,pc,0,0,0,2,0)); count++;
    }
#if DIAG_C && !DIAG_P && !DIAG_Q
    Outcome a=execute(1,0,0,0,0,0,0,0,1),b=execute(0,0,0,0,0,0,0,0,1);
    if (a.values[4].number != 3 || b.values[4].number != 50) { fprintf(stderr,"expected C mutation divergence\n"); return 1; }
    printf("C-mutation-witness reference=3 cached=50\n");
#endif
    if (!diag_fast || !diag_resume) { fprintf(stderr,"missing path coverage\n"); return 1; }
    printf("OK direct checks=%d fast=%d resume=%d\n",count,diag_fast,diag_resume);
    free(fn); bender_deinit(); return 0;
}
'''


def main():
    manifest = json.loads((HERE/'variants/manifest.json').read_text())
    scratch = Path(manifest['scratch'])
    checkout = Path(next(p for p in manifest['input_hashes'] if p.endswith('/build/libbender.a'))).parents[1]
    results = []
    for v in manifest['variants']:
        binary = Path(v['binary'])
        assert hashlib.sha256(binary.read_bytes()).hexdigest() == v['binary_sha256']
        factors = v['factors']
        asm = Path(v['assembly']).read_text()
        symbol = 'nx_1_fast' if v['name'].startswith('W') else 'nx_1'
        match = re.search('_'+symbol+r':\n(.*?)(?=\n_[^\n]+:\n)',asm,re.S)
        assert match, symbol
        body = match[1]
        linked = {'symbol':symbol,'listing_lines':len(body.splitlines()),
                  'poll_call_sites':body.count('_bender_native_poll'),
                  'environment_validation_call_sites':body.count('_bender_env_valid'),
                  'indirect_branches':len(re.findall(r'\tbr\t',body))}
        if 'P' in factors: assert linked['poll_call_sites'] == 0
        if 'D' in factors: assert linked['indirect_branches'] == 0
        result = {'name':v['name'],'linked':linked}
        if v['name'].startswith('W'):
            testdir = scratch/v['name']/'direct-tests'
            testdir.mkdir(exist_ok=True)
            code = Path(v['native_c']).read_text().replace('static BenderNativeStep nx_1(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {',
                'static BenderNativeStep nx_1(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {')
            code = code.replace('if (*pc != d->bytecode) return nx_1_resume(f,d,pc);',
                'if (*pc != d->bytecode) { diag_resume++; return nx_1_resume(f,d,pc); }')
            # Record only actual chosen calls, including the guarded fallback.
            code = code.replace('return nx_1_resume(f,d,pc);\nreturn nx_1_fast',
                'return (++diag_resume, nx_1_resume(f,d,pc));\nreturn nx_1_fast')
            code = code.replace('return nx_1_fast(f,d,pc);', 'diag_fast++; return nx_1_fast(f,d,pc);')
            (testdir/'instrumented.c').write_text(code)
            (testdir/'harness.c').write_text(HARNESS)
            cmd = ['/usr/bin/clang','-O3','-fwrapv','-ffp-contract=off','-w','-I',str(checkout/'build'),'-I',str(checkout/'src/include')]
            cmd += [f'-DDIAG_{f}={int(f in factors)}' for f in ['P','Q','C']]
            cmd += [str(testdir/'harness.c'),str(checkout/'build/libbender.a'),'-lm','-lpthread','-o',str(testdir/'test')]
            proc = subprocess.run(cmd,capture_output=True,text=True)
            (testdir/'compile.log').write_text(proc.stdout+proc.stderr)
            assert proc.returncode == 0, testdir
            proc = subprocess.run([str(testdir/'test')],capture_output=True,text=True)
            result['direct_test'] = {'status':proc.returncode,'stdout':proc.stdout,'stderr':proc.stderr,'command':cmd}
            assert proc.returncode == 0, result
            if v['name'] in ['W', 'W_GCFDPTn']:
                # Separate startup-to-output path coverage probe, never timed.
                probe = '#include <stdio.h>\n#include <stdlib.h>\nstatic unsigned long long diag_fast, diag_resume;\n' + code
                probe += '\nstatic void diag_report(void) { fprintf(stderr,"DIAG fast=%llu resume=%llu\\n",diag_fast,diag_resume); }\n'
                probe += '__attribute__((constructor)) static void diag_setup(void) { atexit(diag_report); }\n'
                (testdir/'coverage.c').write_text(probe)
                probe_cmd = ['/usr/bin/clang','-O3','-fwrapv','-fno-math-errno','-fno-trapping-math','-ffp-contract=off','-w','-DBENDER_AOT_NATIVE_INIT']
                if 'Tn' in factors: probe_cmd += ['-DBENDER_NATIVE_TELEMETRY=0']
                probe_cmd += ['-I',str(checkout/'build'),'-I',str(checkout/'src/include'),str(scratch/'image.c'),str(testdir/'coverage.c'),str(checkout/'build/libbender.a'),'-lm','-lpthread','-o',str(testdir/'coverage')]
                proc = subprocess.run(probe_cmd,capture_output=True,text=True)
                assert proc.returncode == 0, proc.stderr
                import os
                proc = subprocess.run([str(testdir/'coverage'),'200'],capture_output=True,env=dict(os.environ,BENDER_NO_PROFILE='1',LC_ALL='C'))
                assert proc.returncode == 0 and proc.stdout == (scratch/'oracle-200.pbm').read_bytes()
                counts = re.search(rb'DIAG fast=(\d+) resume=(\d+)',proc.stderr)
                assert counts and int(counts[1]) > 0, proc.stderr
                result['image_coverage_probe'] = {'fast_entries':int(counts[1]),'resume_entries':int(counts[2]),'n':200,'stdout_sha256':hashlib.sha256(proc.stdout).hexdigest(),'stderr':proc.stderr.decode(),'command':probe_cmd}
        results.append(result)
        print(v['name'],result.get('direct_test',{}).get('stdout','linked-only').strip(),flush=True)
    (HERE/'variants/verification.json').write_text(json.dumps({'schema':1,'authorship':'AI-authored','results':results},indent=2)+'\n')


if __name__ == '__main__':
    main()

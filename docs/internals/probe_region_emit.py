#!/usr/bin/env python3
"""AI-authored activation-only probes of existing frozen region cohort."""
from pathlib import Path
import hashlib,json,os,re,subprocess,tempfile
ROOT=Path(__file__).resolve().parents[2]
MANIFEST=ROOT/'docs/internals/aot-region-emit-evidence/manifest.json'
def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def main():
 m=json.loads(MANIFEST.read_text());root=Path(tempfile.mkdtemp(prefix='region-emit-activation-',dir='/tmp'));print(root,flush=True)
 runtime=ROOT/'build/libbender.a';assert sha(runtime)==m['runtime_sha256']
 image=Path(m['scratch'])/'hand/image.c'
 env=dict(os.environ,BENDER_NO_PROFILE='1')
 for arm in m['arms']:
  assert sha(arm['path'])==arm['sha256'];native=Path(arm['native_c']);assert sha(native)==arm['native_sha256']
  directory=root/arm['arm'];directory.mkdir();probe=directory/'activation.c';binary=directory/'activation'
  probe.write_text('''static unsigned long long pc0_hits,resume_hits,region_hits;
#define BENDER_NATIVE_MANDEL_HOOK() (++region_hits)
#define BENDER_NATIVE_PC0_HOOK() (++pc0_hits)
#define BENDER_NATIVE_RESUME_HOOK() (++resume_hits)
'''+native.read_text()+'''
static void activation_report(void) { fprintf(stderr,"REGION_ACTIVATION fast=%llu resume=%llu region=%llu\\n",pc0_hits,resume_hits,region_hits); }
__attribute__((constructor)) static void activation_setup(void) { atexit(activation_report); }
''')
  cc=['/usr/bin/clang','-O3','-fwrapv','-ffp-contract=off','-fno-fast-math','-w','-DBENDER_AOT_NATIVE_INIT','-I',str(ROOT/'build'),'-I',str(ROOT/'src/include'),str(image),str(probe),str(runtime),'-lm','-lpthread','-o',str(binary)]
  p=subprocess.run(cc,env=env,capture_output=True);(directory/'build.log').write_bytes(p.stdout+p.stderr);assert not p.returncode
  p=subprocess.run([str(binary),'1600'],env=env,capture_output=True);(directory/'activation.log').write_bytes(p.stderr);assert not p.returncode
  digest=hashlib.sha256(p.stdout).hexdigest();expected=next(x['sha256'] for x in arm['outputs'] if x['n']==1600);assert digest==expected
  match=re.search(rb'REGION_ACTIVATION fast=(\d+) resume=(\d+) region=(\d+)',p.stderr);assert match
  fast,resume,region=map(int,match.groups());assert (fast,resume,region)==(2560000,306388,56594233)
  arm['activation']={'probe_n':1600,'fast_entries':fast,'resume_entries':resume,'region_visits':region,'probe_binary':str(binary),'probe_sha256':sha(binary),'probe_c':str(probe),'probe_c_sha256':sha(probe),'probe_build_command':cc,'probe_log':str(directory/'activation.log'),'stdout_sha256':digest,'timing_eligible':False}
  assert sha(arm['path'])==arm['sha256'];print(arm['arm'],fast,resume,region,flush=True)
 m['activation_probe_root']=str(root);m['activation_gates_verified']=True
 MANIFEST.write_text(json.dumps(m,indent=2)+'\n');(root/'manifest.json').write_text(json.dumps(m,indent=2)+'\n')
 print('ACTIVATION VERIFIED; frozen timed hashes unchanged',flush=True)
if __name__=='__main__':main()

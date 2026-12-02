"""AI-authored paired whole-call decomposition and same-buffer/same-BLAS control (Darwin)."""
import argparse
import json
import os
from pathlib import Path
import runpy
import shutil
from statistics import median
import subprocess
import time

HERE = Path(__file__).resolve().parent
m = runpy.run_path(str(HERE/"build.py"))

DRIVER = r'''
(repeat 6
  (def t (os/clock :monotonic))
  (def x (randmatmul 1000))
  (def dt (- (os/clock :monotonic) t))
  (assert (= x 251.759215809403))
  (printf "ordinary %.9f" (* 1000 dt)))
(def dir (os/getenv "MATRIX_DATA"))
(def a (buffer (slurp (string dir "/a"))))
(def b (buffer (slurp (string dir "/b"))))
(def c (buffer/new-filled 8000000 0))
(repeat 6
  (def t (os/clock :monotonic))
  (cblas_dgemm 102 111 111 1000 1000 1000 1.0 a 1000 b 1000 0.0 c 1000)
  (def dt (- (os/clock :monotonic) t))
  (printf "shared %.9f" (* 1000 dt)))
(spit (string dir "/bender-output") c)
'''


def run(out, images, vm, archive):
    out.mkdir(parents=True,exist_ok=False)
    sel=images/"selection"
    raw=(sel/"dgemm/mode-0.bin").read_bytes()
    if len(raw)!=24_000_000 or m["sha"](sel/"dgemm/mode-0.bin")!="d599f8ab95dd31b951ff27116dcef4028079ef4ce5cb4492c239cf0a97d045a8":
        raise ValueError("expected previously verified full DGEMM snapshot")
    for i,name in enumerate(["a","b","product"]):
        (out/name).write_bytes(raw[i*8_000_000:(i+1)*8_000_000])
    prog,image,exe,lib=(out/n for n in ("phase.ben","phase.c","phase","clock.dylib"))
    prog.write_text(m["replace_once"]((images/"perf.ben").read_text(),"\n(main)\n",DRIVER+"\n"))
    cmds=[[vm,m["REPO"]/"tools/mkimage.ben",prog,"--native",images/"candidate-native/native-names.txt",image],
          m["link_command"](exe,image,sel/"candidate.c",archive),
          ["cc","-O2","-dynamiclib",HERE/"dgemm-clock.c","-o",lib]]
    t=time.perf_counter()
    for i,cmd in enumerate(cmds):
        m["run"](cmd,m["SETTINGS"],out/f"build{i}.log")
    build_s=time.perf_counter()-t
    settings=dict(m["PROBE_SETTINGS"],BENDER_MICRO_VM_FILL="1",BENDER_BLAS_LIB=str(lib),MATRIX_DATA=str(out),
                  JULIA_NUM_THREADS="1",VECLIB_MAXIMUM_THREADS="1",OPENBLAS_NUM_THREADS="1",OMP_NUM_THREADS="1")
    env={k:v for k,v in os.environ.items() if not k.startswith(("BENDER_","JANET_","JULIA_","PI_"))}
    env.update(settings)
    runners={"bender":[exe],"julia":[shutil.which("julia"),"--startup-file=no","-t1",HERE/"dgemm-phases.jl"]}
    blocks=[]
    for i in range(6):
        block={}
        for label in (("bender","julia") if i%2==0 else ("julia","bender")):
            result=out/(label+"-output")
            result.unlink(missing_ok=True)
            t=time.perf_counter()
            p=subprocess.run(runners[label],env=env,capture_output=True,text=True,check=True)
            wall=time.perf_counter()-t
            if result.read_bytes()!=raw[16_000_000:]:
                raise ValueError("product diverged")
            def rows(key,txt):
                return [list(map(float,l.split()[1:])) for l in txt.splitlines() if l.startswith(key+" ")]
            ordinary,shared,blas=rows("ordinary",p.stdout),rows("shared",p.stdout),rows("blas-ns",p.stderr)
            if (len(ordinary),len(shared),len(blas))!=(6,6,12 if label=="bender" else 6):
                raise ValueError((p.stdout,p.stderr))
            def phase(j):
                total=ordinary[j][0]
                multiply=blas[j][0]/1e6 if label=="bender" else ordinary[j][1]
                return dict(total=total,multiply=multiply,other=total-multiply,shared=shared[j][0],
                            shared_blas=blas[-6+j][0]/1e6)
            block[label]=dict(wall_s=wall,warmup=phase(0),warm=[phase(j) for j in range(1,6)])
        blocks.append(block)
    summary={lang:{k:median(median(s[k] for s in b[lang]["warm"]) for b in blocks)
                   for k in ("total","multiply","other","shared","shared_blas")} for lang in runners}
    info=dict(authorship="AI-authored decomposition; not official suite scores",blocks=blocks,summary=summary,
              settings=settings,commands=[list(map(str,c)) for c in cmds],runners={k:list(map(str,v)) for k,v in runners.items()},
              build_s=build_s,hashes={str(p):m["sha"](p) for p in (archive,exe,lib,sel/"candidate.c",prog,vm,
                                      out/"product",HERE/"dgemm-phases.jl",HERE/"dgemm-clock.c")})
    (out/"results.json").write_text(json.dumps(info,indent=2)+"\n")
    print(summary)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for a in ("output","images","vm","archive"):
        p.add_argument(a,type=Path)
    args=p.parse_args()
    run(*(v.resolve() for v in vars(args).values()))

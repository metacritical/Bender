"""AI-authored paired live CLI measurement, separate from the preregistration witness."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
from statistics import geometric_mean, median
import subprocess
import time

HERE=Path(__file__).resolve().parent
REPO=HERE.parents[2]


def measure(exe,out):
    fixture=REPO/"examples/desktop-jit/polynomial.ben"
    argv=[str(exe),"--threshold","8","--calls","50008",str(fixture),"2","3"]
    blocks=[]
    for i in range(6):
        block={}
        for mode in (("","clang") if i%2==0 else ("clang","")):
            start=time.monotonic()
            p=subprocess.run(argv,env=dict(os.environ,BENDER_JIT=mode),capture_output=True,text=True,check=True)
            elapsed=1000*(time.monotonic()-start)
            r=json.loads(p.stdout)
            goal=50000 if mode else 0
            assert r["entries"]==r["native_return_exits"]==goal and r["ops"]==6*goal,r
            assert r["number_bits"]=="4035000000000000" and r["first_native_call"]==(9 if mode else 0),r
            r["external_process_ms"]=elapsed
            block[mode or "off"]=r
        blocks.append(block)
    keys=("compile_link_ms","emit_ms","load_lookup_ms","verify_install_ms","first_result_ms","first_native_ms",
          "jit_ms","after_threshold_calls_ms","external_process_ms")
    summary={a:{k:median(b[a][k] for b in blocks) if blocks[0][a][k] is not None else None
                for k in keys} for a in ("off","clang")}
    ratio=geometric_mean(b["clang"]["after_threshold_calls_ms"]/b["off"]["after_threshold_calls_ms"] for b in blocks)
    hashes={str(p.relative_to(exe.parent)) if p.is_relative_to(exe.parent) else p.name:
            hashlib.sha256(p.read_bytes()).hexdigest() for p in
            (exe,exe.parent/"desktop-jit/host",exe.parent/"desktop-jit/include/desktop-unit.h",fixture)}
    info=dict(authorship="AI-authored live desktop JIT screen",host=platform.platform(),command=argv,
              summary=summary,paired_post_threshold_ratio=ratio,blocks=blocks,sha256=hashes)
    out.write_text(json.dumps(info,indent=2)+"\n")
    print(summary,ratio)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("launcher",type=Path)
    p.add_argument("new_output",type=Path)
    a=p.parse_args()
    if a.new_output.exists():
        p.error("supply a new output file")
    measure(a.launcher.resolve(),a.new_output)

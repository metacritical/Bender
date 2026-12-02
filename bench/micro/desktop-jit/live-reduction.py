"""AI-authored short/long, cold-process live-JIT crossover measurement."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
from statistics import geometric_mean,median
import struct
import subprocess
import time

HERE=Path(__file__).resolve().parent


def run(exe,out):
    example=HERE.parents[2]/"examples/desktop-jit/reciprocal-squares.ben"
    n=100000
    expected=0.
    for i in range(1,n+1):
        expected+=1./(i*i)
    bits=struct.pack(">d",expected).hex()
    arms=("off","clang")
    rows={}
    for calls in (2,1024):
        cmd=[str(exe),"--threshold","1","--calls",str(calls),str(example),"1",str(n+1),"0"]
        blocks=[]
        for k in range(6):
            block={}
            for a in arms if k%2==0 else reversed(arms):
                start=time.monotonic()
                p=subprocess.run(cmd,env=dict(os.environ,BENDER_JIT=a if a=="clang" else ""),
                                 capture_output=True,text=True,check=True)
                wall=(time.monotonic()-start)*1000
                v=json.loads(p.stdout)
                assert v["number_bits"]==bits and v["calls"]==calls,v
                native=a=="clang"
                assert v["first_native_call"]==(2 if native else 0),v
                assert v["native_return_exits"]==(calls-1 if native else 0),v
                assert (v["entries"]>=calls-1 and v["ops"]>n) if native else v["entries"]==v["ops"]==0
                v.update(external_wall_ms=wall,post_threshold_ms_per_call=v["after_threshold_calls_ms"]/(calls-1))
                block[a]=v
            blocks.append(block)
        metrics=("external_wall_ms","post_threshold_ms_per_call","jit_ms","first_result_ms","first_native_ms")
        summary={a:{key:median(b[a][key] for b in blocks) for key in metrics} for a in arms}
        paired={key:geometric_mean(b["clang"][key]/b["off"][key] for b in blocks)
                for key in ("external_wall_ms","post_threshold_ms_per_call")}
        rows[str(calls)]=dict(command=cmd,blocks=blocks,summary=summary,paired=paired)
        print(calls,summary,paired,flush=True)
    p=dict(authorship="AI-authored live bounded reduction measurement",host=platform.platform(),
           threshold=1,terms_per_call=n,expected_bits=bits,runs=rows,
           host_sha256=hashlib.sha256((exe.parent/"desktop-jit/host").read_bytes()).hexdigest(),
           example_sha256=hashlib.sha256(example.read_bytes()).hexdigest())
    with out.open("x") as f:
        json.dump(p,f,indent=2);f.write("\n")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("launcher",type=Path)
    p.add_argument("new_output",type=Path)
    args=p.parse_args()
    run(args.launcher.resolve(),args.new_output)

"""AI-authored matched VM/JIT/Julia warm and whole-launch panel for one bounded reduction."""
import itertools
import json
import os
from pathlib import Path
import platform
import shutil
import statistics
import subprocess
import sys
import time

HERE=Path(__file__).resolve().parent
exe,output=(Path(p).resolve() for p in sys.argv[1:])
n,calls=100000,1024
bits="3ffa519be5fbb345"
common=[str(exe),"--threshold","1","--calls",str(calls),str(HERE.parents[2]/"examples/desktop-jit/reciprocal-squares.ben"),
        "1",str(n+1),"0"]
commands={"vm":common,"jit":common,"julia":[shutil.which("julia"),"--startup-file=no","-t1",str(HERE/"reduction.jl"),
                                           str(n+1),str(calls),bits]}
blocks=[]
for order in itertools.permutations(commands):
    block={}
    for a in order:
        start=time.monotonic()
        proc=subprocess.run(commands[a],capture_output=True,text=True,check=True,
                            env=dict(os.environ,BENDER_JIT="clang" if a=="jit" else "",JULIA_NUM_THREADS="1"))
        wall=1000*(time.monotonic()-start)
        if a=="julia":
            data=dict(s.split() for s in proc.stdout.splitlines())
            assert data["bits"]==bits
            kernel=float(data["kernel_ms"])
        else:
            data=json.loads(proc.stdout)
            assert data["number_bits"]==bits and data["native_return_exits"]==(calls-1 if a=="jit" else 0),data
            kernel=data["after_threshold_calls_ms"]/(calls-1)
        block[a]=dict(warm_ms=kernel,wall_ms=wall,observations=data)
    blocks.append(block)
summary={a:{m:statistics.median(b[a][m] for b in blocks) for m in ("warm_ms","wall_ms")} for a in commands}
r=dict(authorship="AI-authored matched one-reduction panel",host=platform.platform(),
       julia=subprocess.check_output([commands["julia"][0],"--version"],text=True).strip(),
       calls=calls,terms=n,summary=summary,blocks=blocks,commands=commands)
with output.open("x") as f:
    json.dump(r,f,indent=2);f.write("\n")
print(summary)

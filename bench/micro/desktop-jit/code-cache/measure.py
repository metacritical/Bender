"""AI-authored paired fresh-process comparison of uncached, first-use and reusable JIT code."""
import argparse
import hashlib
import itertools
import json
import math
import os
from pathlib import Path
import platform
import statistics
import subprocess
import sys
import time

HERE=Path(__file__).resolve().parent
REPO=HERE.parents[3]

def run(exe,out):
    out.mkdir(mode=0o700,parents=True,exist_ok=False)
    source=REPO/"examples/desktop-jit/reciprocal-squares.ben"
    shared=out/"reused"; shared.mkdir(mode=0o700)
    env=dict(os.environ,BENDER_JIT="clang")
    def call(path=None,audit=None,args=("1","100001","0"),n=9):
        cmd=([sys.executable,"-I",str(HERE/"audit_hit.py"),str(audit)] if audit else [])+[str(exe)]
        cmd+=["--threshold","1","--calls",str(n)]
        if path is not None:
            cmd+=["--cache-dir",str(path)]
        cmd+=[str(source),*args]
        start=time.monotonic()
        p=subprocess.run(cmd,env=env,capture_output=True,text=True,check=True,timeout=60)
        wall=1000*(time.monotonic()-start)
        data=json.loads(p.stdout)
        assert data["status"]=="installed" and data["native_return_exits"]==n-1 and data["first_native_call"]==2,data
        data["external_wall_ms"]=wall
        return data
    def count(r):
        return r["compiler_invocations"]
    prime=call(shared)
    assert (count(prime)==1 and prime["cache_status"]=="miss" and prime["cache_published"]
            and prime["number_bits"]=="3ffa519be5fbb345"),prime
    proof=call(shared,out/"execs.json",args=("1","1","-0.0"),n=4)
    launches=json.loads((out/"execs.json").read_text())
    assert len(launches)==1 and launches[0]["executable"]=="host",launches
    assert (count(proof)==0 and proof["cache_status"]=="hit" and proof["cache_key"]==prime["cache_key"]
            and proof["number_bits"]=="8000000000000000"),proof
    blocks=[]
    orders=list(itertools.permutations(("off","miss","hit")))
    for i,order in enumerate(orders+orders[::-1]):
        fresh=out/f"fresh-{i}";fresh.mkdir(mode=0o700)
        block={}
        for a in order:
            r=call({"off":None,"miss":fresh,"hit":shared}[a])
            assert count(r)==int(a!="hit") and r["number_bits"]=="3ffa519be5fbb345",r
            assert r["cache_status"]=={"off":"disabled","miss":"miss","hit":"hit"}[a],r
            if a!="off":
                assert r["cache_key"]==prime["cache_key"],r
            if a=="hit":
                assert r["compile_link_ms"] is None,r
            assert (r["entries"],r["ops"])==(prime["entries"],prime["ops"]),r
            block[a]=r
        blocks.append(block)
    summary={a:{key:statistics.median(b[a][key] for b in blocks) if blocks[0][a][key] is not None else None for key in
             ("external_wall_ms","jit_ms","after_threshold_calls_ms","load_lookup_ms","emit_ms",
              "cache_lookup_ms","cache_publish_ms","compile_link_ms")}
             for a in ("off","miss","hit")}
    z=[math.log(b["hit"]["external_wall_ms"]/b["off"]["external_wall_ms"]) for b in blocks]
    m=statistics.mean(z);h=2.201*statistics.stdev(z)/math.sqrt(len(z))
    result=dict(authorship="AI-authored persistent JIT artifact screen",host=platform.platform(),summary=summary,
                paired_hit_over_off=[math.exp(v) for v in (m,m-h,m+h)],prime=prime,audited_hit=proof,
                controller_process_launches=launches,blocks=blocks,
                launcher_sha256=hashlib.sha256(exe.read_bytes()).hexdigest(),source_sha256=hashlib.sha256(source.read_bytes()).hexdigest(),
                package_sha256={name:hashlib.sha256((exe.parent/"desktop-jit"/name).read_bytes()).hexdigest()
                                for name in ("host","cache.py","cache_recipe.py","child.py")})
    (out/"results.json").write_text(json.dumps(result,indent=2)+"\n")
    print(summary, result["paired_hit_over_off"])

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("launcher",type=Path)
    p.add_argument("new_output",type=Path)
    a=p.parse_args();run(a.launcher.resolve(),a.new_output.resolve())

"""AI-authored same-artifact proof: capture the verified staging bytes from a real cache hit."""
import argparse
import json
import os
from pathlib import Path
import runpy
from types import SimpleNamespace
from unittest.mock import patch

HERE=Path(__file__).resolve().parent
REPO=HERE.parents[3]


def verify(exe,cache,out):
    os.environ["BENDER_JIT"]="clang"
    out.mkdir(mode=0o700,parents=True,exist_ok=False)
    tools=runpy.run_path(str(exe))
    cls=tools["ArtifactCache"]; restore=cls.restore
    staged=out/"staged.dylib"
    def observe(self,source,path):
        accepted=restore(self,source,path)
        if accepted:
            with staged.open("xb") as f:
                f.write(path.read_bytes())
        return accepted
    def forbidden(*_):
        raise ValueError("real cache hit required, not recompilation")
    args=SimpleNamespace(file=REPO/"examples/desktop-jit/reciprocal-squares.ben",threshold=1,calls=5,
                         numbers=["1","100001","0"],cache_dir=cache)
    with patch.object(cls,"restore",observe):
        r=tools["launch"](args,forbidden)
    assert r["cache_status"]=="hit" and r["compiler_invocations"]==0 and r["native_return_exits"]==4,r
    assert r["first_native_call"]==2 and r["number_bits"]=="3ffa519be5fbb345",r
    directory=HERE.parent/"reduction-replay"
    harness=runpy.run_path(str(directory/"run.py"))
    driver=harness["Replay"](out,exe.parent)
    trace=driver.command(driver.host,"dlopen",directory/"reciprocal.ben",staged)
    baseline=json.loads((directory/"receipt.json").read_text())["fixtures"]["reciprocal"]["trace_sha256"]["dlopen"]
    assert harness["sha"](trace)==baseline,"cached code replay mismatch"
    (out/"trace.jsonl").write_bytes(trace)
    info=dict(authorship="AI-authored exact replay of the staged cache-hit artifact",hit=r,
              staged_sha256=harness["sha"](staged),trace_sha256=baseline,observed=harness["summary"](harness["trace"](trace)))
    (out/"receipt.json").write_text(json.dumps(info,indent=2)+"\n")
    print(r["cache_status"],r["compiler_invocations"],info["observed"]["completed"],info["observed"]["parks"])


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("launcher","primed_directory","output"):
        p.add_argument(k,type=Path)
    a=p.parse_args();verify(*(v.resolve() for v in vars(a).values()))

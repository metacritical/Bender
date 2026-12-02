"""AI-authored offline gate on the exact generic and PGO libraries from the training experiment."""
import argparse
import json
from pathlib import Path
import runpy

HERE=Path(__file__).resolve().parent


def verify(directory,build):
    out=directory/"replay"
    out.mkdir()
    source=HERE.parent/"reduction-replay"
    h=runpy.run_path(str(source/"run.py"))
    driver=h["Replay"](out,build)
    fixture=source/"reciprocal.ben"
    expected=json.loads((source/"receipt.json").read_text())["fixtures"]["reciprocal"]["trace_sha256"]["dlopen"]
    p={}
    for name in ("plain","pgo"):
        dso=directory/(name+".dylib")
        trace=driver.command(driver.host,"dlopen",fixture,dso)
        (out/f"{name}.jsonl").write_bytes(trace)
        observed=h["summary"](h["trace"](trace))
        digest=h["sha"](trace)
        if digest!=expected:
            raise ValueError(f"{name}: interpreter/native replay differs from original")
        p[name]=dict(trace_sha256=digest,dylib_sha256=h["sha"](dso),observations=observed)
    with (out/"receipt.json").open("x") as f:
        json.dump(p,f,indent=2);f.write("\n")
    print({k:(v["observations"]["completed"],v["observations"]["parks"]) for k,v in p.items()})


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("training_directory",type=Path)
    p.add_argument("--build",type=Path,default=HERE.parents[3]/"build")
    a=p.parse_args()
    verify(a.training_directory.resolve(),a.build.resolve())

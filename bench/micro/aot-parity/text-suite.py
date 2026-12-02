"""Score the one-line printing change in two full native AOT images vs Julia."""
import hashlib
import json
import os
from pathlib import Path
import runpy
import subprocess
import sys
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
ORIGINAL = '(buffer/push-string buf (string/format "%d %d\\n" i (+ i 1)))'
DIRECT = '(buffer/format buf "%d %d\\n" i (+ i 1))'


def run(out):
    out.mkdir(mode=0o700, parents=True, exist_ok=False)
    source = (HERE.parent / "upstream/bender/perf.ben").read_text()
    assert source.count(ORIGINAL) == 1
    env = {k:v for k,v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
    env.update(BENDER_TOOLS=str(ROOT/"tools"), BENDER_NATIVE_EXECUTORS="1",
               BENDER_NATIVE_SCALAR_STRIPS="1", BENDER_TIMESLICE="1", BENDER_NO_PROFILE="1")
    builds = {}
    for name, body in (("original",source), ("direct", source.replace(ORIGINAL,DIRECT))):
        arm = out / name
        arm.mkdir()
        src = arm / "suite.ben"
        src.write_text(body)
        image = arm / "suite"
        start = time.monotonic()
        with (arm/"build.log").open("w") as log:
            subprocess.run([ROOT/"build/bender","--aot",src,"--native","--no-auto-pgo","-o",image],
                           cwd=ROOT,env=env,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=120)
        builds[name] = dict(build_s=time.monotonic()-start, source_sha256=hashlib.sha256(src.read_bytes()).hexdigest(),
                            image_sha256=hashlib.sha256(image.read_bytes()).hexdigest())
    runpy.run_path(str(HERE.parent/"aot/suite-screen.py"))["run"](out/"original/suite",out/"direct/suite",out/"panel")
    raw = json.loads((out/"panel/results.json").read_text())
    # Local raw file retains exact commands/paths. Publish samples and inputs without temp paths.
    result = {k:raw[k] for k in ("authorship","host","revision","settings","julia","blocks","summary")}
    validation = {arm: {k:v[k] for k in ("values","print_bytes","print_sha256","stderr")}
                  for arm,v in raw["validation"].items()}
    result.update(builds=builds, validation=validation,
                  julia_source_sha256=hashlib.sha256((HERE.parent/"upstream/julia/perf.jl").read_bytes()).hexdigest())
    (out/"text-suite.json").write_text(json.dumps(result,indent=2)+"\n")


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve())

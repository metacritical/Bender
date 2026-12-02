"""Test-only process-launch witness around the unmodified installed desktop launcher."""
import json
import os
from pathlib import Path
import runpy
import sys

log,launcher=sys.argv[1:3]
sys.argv=sys.argv[2:]
host=Path(launcher).resolve().parent/"desktop-jit"/"host"
events=[]
def audit(event,args):
    if event in ("subprocess.Popen","os.posix_spawn","os.exec","os.system"):
        if event=="os.system":
            raise RuntimeError("unexpected shell on cache hit")
        exe,argv=args[:2]
        if Path(os.fsdecode(exe)).resolve()!=host or events:
            raise RuntimeError(f"unexpected process on cache hit: {exe}")
        events.append(dict(event=event,executable=host.name,guest=Path(argv[1]).name,
                           threshold=argv[2],calls=argv[3],artifact=Path(argv[4]).name,numbers=argv[5:]))
sys.addaudithook(audit)
try:
    runpy.run_path(launcher,run_name="__main__")
finally:
    Path(log).write_text(json.dumps(events,indent=2)+"\n")

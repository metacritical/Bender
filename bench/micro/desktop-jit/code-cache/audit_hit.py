"""Test-only process-launch witness around the unmodified installed desktop launcher."""
import json
import os
from pathlib import Path
import runpy
import sys

log,launcher=sys.argv[1:3]
sys.argv=sys.argv[2:]
events=[]
def audit(event,args):
    if event in ("subprocess.Popen","os.posix_spawn"):
        exe,argv=args[:2]
        events.append([str(exe),list(map(str,argv))])
        name=Path(os.fsdecode(exe)).name
        if (name in ("clang","clang++","cc","gcc","ld","ld-classic") or
                (name=="xcrun" and any(str(a) in ("clang","ld") for a in argv[1:]) and
                 not any(str(a) in ("-f","--find") for a in argv[1:]))):
            raise RuntimeError("cache hit attempted compiler/linker invocation")
sys.addaudithook(audit)
try:
    runpy.run_path(launcher,run_name="__main__")
finally:
    Path(log).write_text(json.dumps(events,indent=2)+"\n")

"""AI-authored diagnostic: identical executable, skip two costly registrations at startup."""
import argparse
import json
from pathlib import Path
import runpy
import subprocess
import time


HERE = Path(__file__).resolve().parent
m = runpy.run_path(str(HERE/"build.py"))


def run(images,archive,root):
    root.mkdir(exist_ok=False)
    native = images/"candidate-native/native.c"
    manifest = dict(s.split(" ",1) for s in (native.parent/"native-executors.txt").read_text().splitlines())
    text = native.read_text()
    targets = {}
    for name in ("buffer-rand!","randmatmul"):
        id_, = [i for i,n in manifest.items() if n==name]
        targets[id_] = name
        call = f"bender_native_registry_add(&nx_{id_}_code);"
        text = m["replace_once"](text,call,'if (!use_vm_fill) '+call)
        case = f"case {id_}: ok = bender_native_register(f, &nx_{id_}_code); break;"
        text = m["replace_once"](text,case,case.replace("ok =","if (!use_vm_fill) ok ="))
    first = text.index("    if (!use_vm_fill)")
    text = text[:first] + ('    const char *fill_mode = getenv("BENDER_MICRO_VM_FILL");\n'
                           '    use_vm_fill = fill_mode && !strcmp(fill_mode,"1");\n') + text[first:]
    text = "static int use_vm_fill;\n" + text
    unit = root/"candidate.c"
    unit.write_text(text)
    binary = root/"select"
    cmd=m["link_command"](binary,images/"candidate.c",unit,archive)
    start = time.perf_counter()
    subprocess.run(cmd,cwd=m["REPO"],check=True)
    elapsed=time.perf_counter()-start
    settings=dict(m["PROBE_SETTINGS"],OPENBLAS_NUM_THREADS="1",OMP_NUM_THREADS="1",VECLIB_MAXIMUM_THREADS="1")
    probes = {}
    for a,mode in (("off","0"),("on","1")):
        path=root/f"{a}-profile.json"
        m["run"]([binary,"--work-profile",path],dict(settings,BENDER_MICRO_VM_FILL=mode),root/f"{a}.log")
        p=json.loads(path.read_text())
        rows={r["name"]:r["entries"] for r in p["top_native_ops"]}
        if mode=="0" and not all(rows.get(name,0)>0 for name in targets.values()):
            raise ValueError(rows)
        # On: the unchanged generated image attempted to attach both unit IDs.
        # No matching registration was installed. They cannot run natively.
        if mode=="1" and any(rows.get(name,0) for name in targets.values()):
            raise ValueError(rows)
        log=(root/f"{a}.log").read_text().splitlines()
        refusals={s.split("=")[-1] for s in log if s.startswith("native executor registration refused id=")}
        if refusals != (set(targets) if mode=="1" else set()):
            raise ValueError(f"unexpected explicit attachment refusals: {refusals}")
        p["explicit_refusals"]=sorted(refusals)
        probes[a]=p
    info=dict(authorship="AI-authored per-image admission diagnostic",targets=targets,probes=probes,
              settings=settings,link=list(map(str,cmd)),link_s=elapsed,
              hashes={str(p):m["sha"](p) for p in (images/"candidate.c",native,unit,binary,archive)})
    (root/"probe.json").write_text(json.dumps(info,indent=2)+"\n")
    print(binary)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("image_directory",type=Path)
    p.add_argument("archive",type=Path)
    p.add_argument("--output",type=Path)
    a=p.parse_args()
    run(a.image_directory.resolve(),a.archive.resolve(),(a.output or a.image_directory/"admission").resolve())
